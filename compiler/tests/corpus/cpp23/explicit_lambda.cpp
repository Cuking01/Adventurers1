// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/cxx2b-deducing-this-constexpr.cpp, GH68070.
constexpr auto times = [x = 3]<class Self>(this Self&& self, int i) -> int {
    return i ? x + self(i - 1) : 0;
};
constexpr auto factorial = [](this auto&& self, int i) -> int {
    return i < 2 ? 1 : i * self(i - 1);
};
static_assert(times(4) == 12 && factorial(4) == 24);

int main() {
    return times(6) + factorial(4);
}
