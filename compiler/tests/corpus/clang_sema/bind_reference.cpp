// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/cxx1z-decomposition.cpp.
template<class X, class Y> struct Pair { X first; Y second; };
constexpr int edit(Pair<int, int>&& p) {
    auto& [a, b] = p;
    if (&a != &p.first || &b != &p.second || &a == &b) return -1;
    a += b;
    return p.first + b;
}
constexpr Pair<int, int> point{9, 6};
constexpr const Pair<int, int>& read() { return point; }
static_assert(edit({1, 2}) == 5);
int main() {
    const auto& [x, y] = read();
    if (&x != &point.first || &y != &point.second) return 1;
    return edit({7, 10}) + x + y;
}
