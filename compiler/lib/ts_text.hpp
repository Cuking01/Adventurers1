#pragma once
// VM words. A string stores the number of Unicode scalars followed by its contents.
// All callers keep inputs rooted until the returned pointer has been handed off.
unsigned* __ts_allocate(unsigned n, unsigned* descriptor);

namespace text_detail {
inline unsigned* text(unsigned n) {
    auto s = __ts_allocate(n + 1, nullptr);
    s[0] = n;
    return s;
}

inline bool equalAt(unsigned* s, unsigned* pattern, unsigned offset) {
    for (unsigned i = 1; i <= pattern[0]; ++i)
        if (s[offset + i] != pattern[i]) return false;
    return true;
}

// Return n+1 when no match is possible. An empty pattern matches every
// boundary, including position n.
inline unsigned findText(unsigned* s, unsigned* pattern, unsigned from) {
    unsigned n = s[0], m = pattern[0];
    for (unsigned i = from; i + m <= n; ++i)
        if (equalAt(s, pattern, i)) return i;
    return n + 1;
}
} // namespace text_detail
