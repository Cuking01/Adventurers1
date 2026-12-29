struct Parts {
    unsigned lo : 4, hi : 6;
    unsigned full;
};
constexpr int change(Parts& p, bool first, bool word) {
    if (word) ++p.full;
    else if (first) ++p.lo;
    else ++p.hi;
    return p.lo + p.hi + p.full;
}
// Clang 18 can evaluate this expression but cannot emit native code for it.
constexpr bool choose() {
    Parts p{2, 4, 7};
    for (int i = 0; i != 3; ++i)
        (i == 0 ? p.full : (i == 1 ? p.lo : p.hi)) += 1;
    return p.full == 8 && p.lo == 3 && p.hi == 5;
}
static_assert(choose());
constexpr unsigned read(const unsigned& v) { return v; }
constexpr int verify() {
    Parts p{2, 4, 7};
    const unsigned& saved = p.lo;
    ++p.lo;
    if (saved != 2 || read(p.lo) != 3) return -1;
    auto& [x, y, z] = p;
    int before = x++;
    if (y++ != 4 || p.hi != 5 || before != 3) return -2;
    if (change(p, true, false) != 17 || p.lo != 5) return -3;
    if (change(p, false, false) != 18 || p.hi != 6) return -4;
    if (change(p, true, true) != 19 || p.full != 8) return -5;
    unsigned large = 67;
    unsigned result = (x = large);
    return result * 10 + y;
}
static_assert(verify() == 36);
int main() {
    Parts p{};
    int count = 0;
    auto at = [&]() -> Parts& {
        ++count;
        return p;
    };
    at().hi |= 34;
    at().lo += p.hi;
    if (count != 2 || p.lo != 2 || p.hi != 34) return -6;
    return verify();
}
