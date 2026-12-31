#include "advcc/optimize.hpp"
#include "advcc/analysis.hpp"
#include "closed.hpp"
#include "scalarize.hpp"

#include <stdexcept>

namespace advcc::ir {

static void checkInput(const Module& m, unsigned level) {
    if (level > 2) throw std::invalid_argument("expected optimization level 0, 1 or 2");
    verify(m);
}

static void optimizePipeline(Module& m, unsigned level, std::span<const Index> cells,
                             std::vector<PassReport>& reports) {
    if (!level) return;
    // After a late expansion only the modified callers need local cleanup.
    std::span<const Id> subset;
    auto each = [&](auto pass) {
        if (subset.empty()) {
            for (auto& f : m.functions) pass(f);
        } else {
            for (Id id : subset) pass(m.functions[id]);
        }
    };
    auto local = [&](const char* name, auto pass) {
        auto count = reports.size();
        each([&](Function& f) {
            auto n = size(f);
            if (!pass(f)) return;
            reports.push_back({f.name, name, n, size(f)});
            detail::verifyBody(m, f);
        });
        return count != reports.size();
    };
    auto fold = [&] {
        each([&](Function& f) {
            const auto count = reports.size();
            detail::simplifyFunction(m, f, reports);
            if (count != reports.size()) detail::verifyBody(m, f);
        });
    };
    auto cleanup = [&] {
        local("promote", promote);
        fold();
    };
    cleanup();
    if (level > 1) {
        auto aggregates = [&] {
            if (!local("scalarize", detail::AggregatePass(m))) return false;
            cleanup();
            return true;
        };
        aggregates();
        const auto count = reports.size();
        detail::optimizeCalls(m, reports, cells);
        verify(m);
        if (reports.size() != count) {
            cleanup();
            aggregates();
        }
        auto localCleanup = [&] {
            local("cfg", simplifyCFG);
            if (local("memory", simplifyMemory)) fold();
            const bool ranged = local("ranges", simplifyRanges);
            if (ranged) {
                fold();
                local("cfg", simplifyCFG);
            }
            // A conditional lvalue or a one-iteration copy can now refer to
            // fixed cells. Retry aggregate promotion once for both cases.
            const bool selected = local("select", selectValues);
            if (selected || ranged) {
                const bool promoted = aggregates();
                if (selected && !promoted) fold();
            }
        };
        localCleanup();
        if (auto changed = detail::inlineSmallLeaves(m, reports, cells); !changed.empty()) {
            verify(m);
            subset = changed;
            cleanup();
            aggregates();
            localCleanup();
            subset = {};
        }
        // Cleanup can remove the final escaping use of a local. Don't add
        // new block arguments this late, especially on loop backedges.
        for (auto& f : m.functions) {
            if (f.scalars.empty()) continue;
            const auto n = size(f);
            if (!detail::promoteBlockLocals(f)) continue;
            reports.push_back({f.name, "promote-local", n, size(f)});
            detail::simplifyFunction(m, f, reports);
            detail::verifyBody(m, f);
        }
        // Inlining helpers and threading return blocks can expose a tail position.
        detail::retryTailCalls(m, reports);
        unrollLocalLoops(m, reports);
        // Let full unrolling compare against the original loop first.
        // Otherwise a cheaper initialization can hide a much faster trace.
        if (local("fill", simplifyFills)) fold();
        combine(m, reports);
        verify(m);
        if (local("licm", hoistInvariants)) verify(m);
    } else {
        verify(m);
    }
}

std::vector<PassReport> optimize(Module& m, unsigned level) {
    checkInput(m, level);
    std::vector<PassReport> reports;
    optimizePipeline(m, level, {}, reports);
    return reports;
}

void detail::optimizeProgram(Compilation& result, unsigned level) {
    checkInput(result.module, level);
    result.passes.clear();
    // Only closed programs have a complete root set. Drop unused header
    // definitions and copies in linked instances before optimizing bodies.
    // Inlining and constant folding can expose more dead functions later.
    if (level > 1) pruneFunctions(result);
    optimizePipeline(result.module, level, result.functionCells, result.passes);
    if (level > 1) finishProgram(result);
}
} // namespace advcc::ir
