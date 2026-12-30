#include "ts_text.hpp"

using namespace text_detail;

unsigned* __ts_array(unsigned length, unsigned stride, unsigned* layout);
void __ts_push(unsigned* frame, unsigned count);
void __ts_pop();

namespace {
unsigned* part(unsigned* s, unsigned first, unsigned last) {
    if (first == 0 && last == s[0]) return s;
    auto result = text(last - first);
    for (unsigned i = first; i < last; ++i)
        result[1 + i - first] = s[1 + i];
    return result;
}

// A count pass lets split allocate the backing store exactly once. The
// pattern "" splits into individual scalars without empty edge fields.
unsigned fields(unsigned* s, unsigned* pattern, unsigned limit, unsigned* out) {
    unsigned n = s[0], m = pattern[0], count = 0, first = 0;
    if (!m && limit > n) limit = n;
    if (!m && !out) return limit;
    while (count < limit) {
        unsigned last = m ? findText(s, pattern, first) : first + 1;
        if (last > n) last = n;
        if (out) {
            auto item = part(s, first, last);
            out[count] = reinterpret_cast<unsigned>(item);
        }
        ++count;
        if (last == n) break;
        first = last + m;
    }
    return count;
}
} // namespace

unsigned* __ts_split(unsigned* s, unsigned* pattern, unsigned limit, unsigned* layout) {
    unsigned n = fields(s, pattern, limit, nullptr);
    auto result = __ts_array(n, 1, layout);
    if (!n) return result;
    unsigned frame[3];
    __ts_push(frame, 1);
    frame[2] = reinterpret_cast<unsigned>(result);
    fields(s, pattern, n, reinterpret_cast<unsigned*>(result[2]));
    __ts_pop();
    return result;
}
