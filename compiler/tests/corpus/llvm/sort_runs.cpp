// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/algorithms/alg.sorting/alg.sort/sort/sort.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <algorithm>

int values[34];
bool check() {
    std::sort(values, values + 34);
    if (!std::is_sorted(values, values + 34)) return false;
    // The input is a permutation of i % 3 for 0 <= i < 34.
    for (int i = 0; i < 34; ++i)
        if (values[i] != (i < 12 ? 0 : (i < 23 ? 1 : 2))) return false;
    return true;
}
int main() {
    for (int i = 0; i < 34; ++i) values[i] = ((13 * i + 7) % 34) % 3;
    if (!check()) return __LINE__;
    if (!check()) return __LINE__;
    std::reverse(values, values + 34);
    if (!check()) return __LINE__;
    std::swap_ranges(values, values + 17, values + 17);
    return check() ? 0 : __LINE__;
}
