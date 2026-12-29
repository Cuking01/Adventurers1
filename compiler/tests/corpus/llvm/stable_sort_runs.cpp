// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/algorithms/alg.sorting/alg.sort/stable.sort/stable_sort.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <algorithm>

int entries[34];
bool check() {
    std::stable_sort(entries, entries + 34);
    if (!std::is_sorted(entries, entries + 34)) return false;
    for (int i = 0; i < 34; ++i)
        if (entries[i] != i / 2) return false;
    return true;
}
int main() {
    for (int i = 0; i < 34; ++i) entries[i] = i / 2;
    if (!check()) return __LINE__;
    std::reverse(entries, entries + 34);
    if (!check()) return __LINE__;
    std::swap_ranges(entries, entries + 17, entries + 17);
    if (!check()) return __LINE__;
    std::reverse(entries, entries + 34);
    std::swap_ranges(entries, entries + 17, entries + 17);
    return check() ? 0 : __LINE__;
}
