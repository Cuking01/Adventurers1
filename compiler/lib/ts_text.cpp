// Immutable TS strings use one size cell and one cell per Unicode scalar.
// Inputs stay rooted by the caller. Each routine allocates at most once.
unsigned* __ts_allocate(unsigned n, unsigned* descriptor);

namespace {
unsigned* text(unsigned n) {
    auto s = __ts_allocate(n + 1, nullptr);
    s[0] = n;
    return s;
}

unsigned position(double x, unsigned n, bool relative) {
    if (x != x) return 0;
    if (x >= static_cast<double>(n)) return n;
    if (x <= -static_cast<double>(n)) return 0;
    int i = static_cast<int>(x);
    if (i < 0) return relative ? n + static_cast<unsigned>(i) : 0u;
    return static_cast<unsigned>(i);
}

bool equalAt(unsigned* s, unsigned* pattern, unsigned offset) {
    for (unsigned i = 1; i <= pattern[0]; ++i)
        if (s[offset + i] != pattern[i]) return false;
    return true;
}

// ECMAScript WhiteSpace and LineTerminator, independent of the host locale.
bool blank(unsigned scalar) {
    return (scalar >= 9 && scalar <= 13) || scalar == 32 || scalar == 0xa0 || scalar == 0x1680 ||
           (scalar >= 0x2000 && scalar <= 0x200a) || scalar == 0x2028 || scalar == 0x2029 ||
           scalar == 0x202f || scalar == 0x205f || scalar == 0x3000 || scalar == 0xfeff;
}
} // namespace

unsigned* __ts_concat(unsigned* a, unsigned* b) {
    if (!a[0]) return b;
    if (!b[0]) return a;
    auto s = text(a[0] + b[0]);
    for (unsigned i = 1; i <= a[0]; ++i)
        s[i] = a[i];
    for (unsigned i = 1; i <= b[0]; ++i)
        s[a[0] + i] = b[i];
    return s;
}

// Return 0, 1 or 2 for less than, equal or greater than.
unsigned __ts_compare(unsigned* a, unsigned* b) {
    if (a == b) return 1;
    for (unsigned i = 1; i <= a[0] && i <= b[0]; ++i)
        if (a[i] != b[i]) return a[i] < b[i] ? 0u : 2u;
    return a[0] < b[0] ? 0u : a[0] == b[0] ? 1u : 2u;
}

unsigned* __ts_slice(unsigned* s, double first, double last, unsigned operation) {
    auto n = s[0];
    unsigned start = position(first, n, operation == 0);
    unsigned end = position(last, n, operation == 0);
    if (operation == 2) { // charAt
        if (first <= -1.0) start = n;
        end = start < n ? start + 1 : n;
    }
    if (start > end) {
        if (operation == 1) { // substring
            unsigned tmp = start;
            start = end;
            end = tmp;
        } else
            end = start;
    }
    if (start == 0 && end == n) return s;
    auto result = text(end - start);
    for (unsigned i = 1; i <= result[0]; ++i)
        result[i] = s[start + i];
    return result;
}

double __ts_code(unsigned* s, double index) {
    unsigned i = position(index, s[0], false);
    if (index <= -1.0 || i == s[0]) {
        double zero = static_cast<double>(s[0]) - static_cast<double>(s[0]);
        return zero / zero;
    }
    return static_cast<double>(s[i + 1]);
}

unsigned* __ts_scalar(double code) {
    if (!(code >= 0 && code <= 1114111)) __adv_trap(19);
    unsigned scalar = static_cast<unsigned>(code);
    if (static_cast<double>(scalar) != code || (scalar >= 0xd800 && scalar <= 0xdfff)) __adv_trap(19);
    auto result = text(1);
    result[1] = scalar;
    return result;
}

double __ts_search(unsigned* s, unsigned* pattern, double start, unsigned operation) {
    unsigned n = s[0], m = pattern[0];
    unsigned i = position(start, n, false);
    if (operation == 3) { // lastIndexOf
        if (m > n) return -1;
        if (start != start || i > n - m) i = n - m;
        for (;;) {
            if (equalAt(s, pattern, i)) return static_cast<double>(i);
            if (!i) return -1;
            --i;
        }
    }
    if (operation == 2) { // endsWith
        if (m > i) return -1;
        i -= m;
    }
    if (m > n - i) return -1;
    unsigned last = operation == 0 ? n - m : i;
    for (; i <= last; ++i)
        if (equalAt(s, pattern, i)) return static_cast<double>(i);
    return -1;
}

unsigned* __ts_trim(unsigned* s, unsigned operation) {
    unsigned first = 0, last = s[0];
    if (operation != 2)
        while (first < last && blank(s[first + 1]))
            ++first;
    if (operation != 1)
        while (first < last && blank(s[last]))
            --last;
    return __ts_slice(s, static_cast<double>(first), static_cast<double>(last), 0);
}

unsigned* __ts_repeat(unsigned* s, double count) {
    if (count != count) count = 0;
    if (count <= -1 || count - count != 0) __adv_trap(22);
    if (!s[0]) return s;
    if (count < 1) return text(0);
    if (count >= 4294967296.) __adv_trap(2);
    unsigned n = static_cast<unsigned>(count);
    if (n == 1) return s;
    // Both factors fit into 32 bits. Check the length before adding
    // the size cell or relying on a narrower allocator configuration.
    if (n * s[0] >= 4294967295u) __adv_trap(2);
    auto out = text(n * s[0]);
    unsigned pos = 0;
    for (unsigned copy = 0; copy < n; ++copy)
        for (unsigned i = 1; i <= s[0]; ++i)
            out[++pos] = s[i];
    return out;
}

unsigned* __ts_join(unsigned* array, unsigned* separator) {
    unsigned n = array[0];
    if (!n) return text(0);
    auto items = reinterpret_cast<unsigned*>(array[2]);
    unsigned length = (n - 1) * separator[0];
    if (length >= 4294967295u) __adv_trap(2);
    for (unsigned i = 0; i < n; ++i) {
        // Optional strings occupy one cell. Null and undefined both
        // contribute an empty field, with separators still present.
        if (!items[i] || items[i] == ~0u) continue;
        auto item = reinterpret_cast<unsigned*>(items[i]);
        length += item[0];
        if (length >= 4294967295u) __adv_trap(2);
    }
    auto out = text(length);
    unsigned pos = 0;
    for (unsigned i = 0; i < n; ++i) {
        if (i)
            for (unsigned j = 1; j <= separator[0]; ++j)
                out[++pos] = separator[j];
        if (!items[i] || items[i] == ~0u) continue;
        auto item = reinterpret_cast<unsigned*>(items[i]);
        for (unsigned j = 1; j <= item[0]; ++j)
            out[++pos] = item[j];
    }
    return out;
}
