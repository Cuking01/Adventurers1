#include "ts_text.hpp"

using namespace text_detail;

namespace {
// String patterns have no captures. $$, $&, $` and $' expand against
// the original subject, including when a prior match was already copied.
unsigned copyText(unsigned* out, unsigned pos, unsigned* s, unsigned start, unsigned size) {
    if (!out) {
        if (pos + size >= 4294967295u) __adv_trap(2);
        return pos + size;
    }
    for (unsigned i = 1; i <= size; ++i)
        out[pos + i] = s[start + i];
    return pos + size;
}

unsigned substitute(unsigned* s, unsigned* pattern, unsigned* replacement, unsigned all, unsigned match,
                    unsigned* out) {
    unsigned n = s[0], m = pattern[0], length = replacement[0], pos = 0, first = 0;
    while (match <= n) {
        pos = copyText(out, pos, s, first, match - first);
        first = match + m;
        unsigned literal = 0;
        for (unsigned i = 1; i < length; ++i) {
            if (replacement[i] != '$') continue;
            unsigned token = replacement[i + 1];
            if (token != '$' && token != '&' && token != '`' && token != '\'') continue;
            pos = copyText(out, pos, replacement, literal, i - 1 - literal);
            if (token == '$')
                pos = copyText(out, pos, replacement, i, 1);
            else if (token == '&')
                pos = copyText(out, pos, s, match, m);
            else if (token == '`')
                pos = copyText(out, pos, s, 0, match);
            else
                pos = copyText(out, pos, s, first, n - first);
            literal = ++i;
        }
        pos = copyText(out, pos, replacement, literal, length - literal);
        if (!all) break;
        match = findText(s, pattern, m ? first : first + 1);
    }
    return copyText(out, pos, s, first, n - first);
}
} // namespace

unsigned* __ts_replace(unsigned* s, unsigned* pattern, unsigned* replacement, unsigned all) {
    auto first = findText(s, pattern, 0);
    if (first > s[0]) return s;
    auto out = text(substitute(s, pattern, replacement, all, first, nullptr));
    substitute(s, pattern, replacement, all, first, out);
    return out;
}
