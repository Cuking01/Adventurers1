// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/cxx2b-deducing-this-constexpr.cpp.
struct Scale {
    int base = 10;
    constexpr int add(this const Scale& self, auto... values) {
        return self.base + (values + ... + 0);
    }
    constexpr int operator[](this const Scale& self) { return self.base; }
    constexpr int operator[](this const Scale& self, int i) { return self.base * i; }
    constexpr int operator()(this const Scale& self, int i) { return self[i]; }
    constexpr int operator*(this const Scale& self) { return self.base * 2; }
    constexpr bool operator==(this const Scale& self, int n) { return self.base == n; }
};
constexpr Scale s{};
static_assert(s[] == 10 && s(2) == 20 && *s == 20);
static_assert(s.add() == 10 && s.add(1, 2) == 13);
static_assert(s == 10 && s != 11 && 10 == s);

int main() {
    Scale t{4};
    if (t != 4 || t[] != 4) return 1;
    return t(3) + *t + t.add(3, 7, 8);
}
