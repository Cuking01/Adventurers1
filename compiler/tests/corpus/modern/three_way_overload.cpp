// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/cxx2a-three-way-comparison.cpp.
#include <compare>
struct Distance { int value; };
constexpr int operator<=>(Distance x, Distance y) { return x.value - y.value; }
struct Height {
    int n;
    constexpr int operator<=>(int cutoff) const { return n - cutoff; }
};
static_assert((Distance{9} <=> Distance{3}) == 6);
static_assert(Distance{9} > Distance{3});
static_assert(Height{4} >= 3 && Height{4} < 5);
int main() {
    Height h{17};
    Distance d{31};
    return (d <=> Distance{3}) + h.operator<=>(3);
}
