// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/qualification-conversion.cpp, test_quals and test_aquals.
#include <type_traits>
using PointerRow = int*[2];
using ConstRow = int* const[2];
using UnsafeRow = const int*[2];
static_assert(std::is_convertible_v<int**, const int* const*>);
static_assert(!std::is_convertible_v<int***, const int** const*>);
static_assert(std::is_convertible_v<PointerRow*, ConstRow*>);
static_assert(!std::is_convertible_v<PointerRow*, UnsafeRow*>);

constexpr int score(ConstRow* row) {
    return *(*row)[0] + *(*row)[1];
}
int main() {
    int a = 17, b = 25;
    PointerRow row{&a, &b};
    return score(&row);
}
