// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/algorithms/alg.nonmodifying/alg.search/ranges.search_n.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <algorithm>

int main() {
    int a[] = {6, 6, 8, 6, 6, 8, 6, 6, 8};
    auto first = std::ranges::search_n(a, 2, 6);
    if (first.begin() != a || first.end() != a + 2) return __LINE__;
    auto empty = std::ranges::search_n(a, a, 1, 6);
    if (!empty.empty() || empty.begin() != a) return __LINE__;
    auto zero = std::ranges::search_n(a, 0, 8);
    if (!zero.empty() || zero.begin() != a) return __LINE__;
    auto longer = std::ranges::search_n(a, a + 2, 3, 6);
    if (!longer.empty() || longer.begin() != a + 2) return __LINE__;
    int b[] = {1, 4, 4, 3, 6, 1};
    auto wildcard = [](int x, int y) { return x == 1 || x == y; };
    if (std::ranges::search_n(b, 3, 4, wildcard).end() != b + 3) return __LINE__;
    int c[] = {1, 3, 1, 6, 5, 6};
    auto rounded = [](int v) { return v + (v & 1); };
    auto match = std::ranges::search_n(c, 3, 6, std::ranges::equal_to{}, rounded);
    return match.begin() == c + 3 && match.end() == c + 6 ? 0 : __LINE__;
}
