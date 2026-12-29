// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/numerics/numeric.ops/numeric.ops.lcm/lcm.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <numeric>
#include <initializer_list>
#include <cstdint>
#include <limits>
#include <type_traits>

using I = std::int64_t;
using U = std::uint64_t;
static_assert(std::lcm(-12, -18) == 36);
static_assert(std::lcm(0, 0) == 0);
static_assert(std::is_same_v<decltype(std::lcm(I{}, U{})), U>);
static_assert(std::is_same_v<decltype(std::lcm(U{}, I{})), U>);

int main() {
    for (int i : {-1, 1}) {
        if (std::lcm(i * 36, 0) || std::lcm(0, i * 36)) return __LINE__;
        for (int j : {-1, 1}) {
            if (std::lcm(i * 84, j * 54) != 756 || std::lcm(j * 54, i * 84) != 756) return __LINE__;
        }
    }
    I high = std::numeric_limits<I>::max();
    if (std::lcm(high, high) != high) return __LINE__;
    if (std::lcm(U{3}, I{-5}) != 15) return __LINE__;
    return 0;
}
