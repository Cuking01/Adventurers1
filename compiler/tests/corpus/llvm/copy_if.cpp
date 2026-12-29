// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/algorithms/alg.modifying.operations/alg.copy/ranges.copy_if.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <algorithm>

struct Card { int rank; int id; };
int main() {
    int tests = 0, projections = 0;
    auto even = [&](int n) { ++tests; return (n & 1) == 0; };
    auto read = [&](int n) { ++projections; return n; };
    int values[] = {5, 4, 3, 2, 1};
    int out[5]{};
    auto r = std::ranges::copy_if(values, values + 5, out, even, read);
    if (tests != 5 || projections != 5) return __LINE__;
    if (r.in != values + 5 || r.out != out + 2 || out[0] != 4 || out[1] != 2) return __LINE__;
    Card cards[] = {{1, 2}, {3, 4}, {3, 6}}, hits[2]{};
    auto picked = std::ranges::copy_if(cards, hits, [](int n) { return n == 3; }, &Card::rank);
    if (picked.in != cards + 3 || picked.out != hits + 2) return __LINE__;
    return hits[0].id == 4 && hits[1].id == 6 ? 0 : __LINE__;
}
