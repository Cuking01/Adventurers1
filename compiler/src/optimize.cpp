#include "advcc/optimize.hpp"
#include "advcc/analysis.hpp"

#include <stdexcept>

namespace advcc::ir {

std::vector<PassReport> optimize(Module& m, unsigned level) {
    if (level > 2) throw std::invalid_argument("expected optimization level 0, 1 or 2");
    verify(m);
    std::vector<PassReport> reports;
    if (!level) return reports;
    auto cleanup = [&] {
        for (auto& f : m.functions) {
            const auto before = size(f);
            if (promote(f)) reports.push_back({f.name, "promote", before, size(f)});
        }
        verify(m);
        simplify(m, reports);
        verify(m);
    };
    cleanup();
    if (level > 1) {
        auto aggregates = [&] {
            const auto count = reports.size();
            for (auto& f : m.functions) {
                auto n = size(f);
                if (scalarize(f)) reports.push_back({f.name, "scalarize", n, size(f)});
            }
            if (reports.size() != count) cleanup();
        };
        aggregates();
        const auto count = reports.size();
        inlineCalls(m, reports);
        verify(m);
        if (reports.size() != count) {
            cleanup();
            aggregates();
        }
        for (auto& f : m.functions) {
            auto n = size(f);
            if (simplifyCFG(f)) reports.push_back({f.name, "cfg", n, size(f)});
        }
        verify(m);
        const auto beforeMemory = reports.size();
        for (auto& f : m.functions) {
            auto n = size(f);
            if (simplifyMemory(f)) reports.push_back({f.name, "memory", n, size(f)});
        }
        if (reports.size() != beforeMemory) {
            verify(m);
            simplify(m, reports);
            verify(m);
        }
        combine(m, reports);
        verify(m);
        for (auto& f : m.functions) {
            auto n = size(f);
            if (hoistInvariants(f)) reports.push_back({f.name, "licm", n, size(f)});
        }
        verify(m);
    }
    return reports;
}
} // namespace advcc::ir
