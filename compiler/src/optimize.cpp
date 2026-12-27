#include "advcc/optimize.hpp"
#include "advcc/analysis.hpp"
#include "closed.hpp"
#include "scalarize.hpp"

#include <stdexcept>

namespace advcc::ir {

std::vector<PassReport> optimize(Module& m, unsigned level) {
    if (level > 2) throw std::invalid_argument("expected optimization level 0, 1 or 2");
    verify(m);
    std::vector<PassReport> reports;
    if (!level) return reports;
    auto local = [&](const char* name, auto pass) {
        auto count = reports.size();
        for (auto& f : m.functions) {
            auto n = size(f);
            if (pass(f)) reports.push_back({f.name, name, n, size(f)});
        }
        if (count == reports.size()) return false;
        verify(m);
        return true;
    };
    auto fold = [&] {
        simplify(m, reports);
        verify(m);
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
        optimizeCalls(m, reports);
        verify(m);
        if (reports.size() != count) {
            cleanup();
            aggregates();
        }
        local("cfg", simplifyCFG);
        if (local("memory", simplifyMemory)) fold();
        if (local("ranges", simplifyRanges)) {
            fold();
            local("cfg", simplifyCFG);
        }
        // A conditional lvalue can now be a selection between two known
        // local cells. Fold the resulting value selection to MIN/MAX.
        if (local("select", selectValues) && !aggregates()) fold();
        // Inlining helpers and threading return blocks can expose a
        // tail position. Do not run a new round of inlining.
        detail::retryTailCalls(m, reports);
        unrollLocalLoops(m, reports);
        combine(m, reports);
        verify(m);
        local("licm", hoistInvariants);
    }
    return reports;
}
} // namespace advcc::ir
