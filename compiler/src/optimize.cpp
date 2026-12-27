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
        const auto count = reports.size();
        inlineCalls(m, reports);
        verify(m);
        if (reports.size() != count) cleanup();
        combine(m, reports);
        verify(m);
    }
    return reports;
}
} // namespace advcc::ir
