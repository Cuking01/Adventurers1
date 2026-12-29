// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/lambda-pack-expansion.cpp, GH49266.
struct Unique {
    int score;
    explicit Unique(int n) : score(n) {}
    Unique(const Unique&) = delete;
};
int apply(auto&... values) {
    return [&...items = values] { return (++items.score + ... + 0); }();
}
int main() {
    Unique a{6}, b{13};
    int result = apply(a, b);
    return result + a.score + b.score + apply();
}
