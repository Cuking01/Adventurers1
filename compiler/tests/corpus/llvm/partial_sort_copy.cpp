// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/algorithms/alg.sorting/alg.sort/partial.sort.copy/ranges_partial_sort_copy.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <algorithm>
#include <type_traits>

struct Negate { int operator()(int x) const { return -x; } };
int main() {
    int input[] = {3, 0, 5, 1, 0, 4};
    int sorted[] = {0, 0, 1, 3, 4, 5};
    for (int n = 0; n <= 7; ++n) {
        int out[7] = {8, 8, 8, 8, 8, 8, 8};
        auto result = std::ranges::partial_sort_copy(input, input + 6, out, out + n);
        static_assert(std::is_same_v<decltype(result), std::ranges::partial_sort_copy_result<int*, int*>>);
        int count = n < 6 ? n : 6;
        if (result.in != input + 6 || result.out != out + count) return __LINE__;
        for (int i = 0; i < count; ++i) if (out[i] != sorted[i]) return __LINE__;
        if (out[count] != 8) return __LINE__;
    }
    int top[2]{};
    auto desc = std::ranges::partial_sort_copy(input, top, std::ranges::greater{});
    if (desc.in != input + 6 || desc.out != top + 2 || top[0] != 5 || top[1] != 4) return __LINE__;
    auto by_key = std::ranges::partial_sort_copy(input, top, std::ranges::less{}, Negate{}, Negate{});
    if (by_key.in != input + 6 || by_key.out != top + 2 || top[0] != 5 || top[1] != 4) return __LINE__;
    return 0;
}
