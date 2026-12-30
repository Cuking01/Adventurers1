#include "ts_text.hpp"

using namespace text_detail;

unsigned* __ts_pad(unsigned* s, double target, unsigned* fill, unsigned atEnd) {
    if (!fill[0] || !(target >= static_cast<double>(s[0] + 1))) return s;
    if (target >= 4294967295.) __adv_trap(2);
    unsigned n = static_cast<unsigned>(target);
    unsigned gap = n - s[0];
    auto out = text(n);
    unsigned start = atEnd ? 0u : gap;
    for (unsigned i = 1; i <= s[0]; ++i)
        out[start + i] = s[i];
    unsigned pos = atEnd ? s[0] : 0u;
    unsigned j = 0;
    for (unsigned i = 0; i < gap; ++i) {
        out[++pos] = fill[++j];
        if (j == fill[0]) j = 0;
    }
    return out;
}
