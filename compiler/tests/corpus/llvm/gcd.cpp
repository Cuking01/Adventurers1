// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/numerics/numeric.ops/numeric.ops.gcd/gcd.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <numeric>
#include <initializer_list>
#include <cstdint>
#include <limits>
#include <type_traits>

using I = std::int64_t;
using U = std::uint64_t;
static_assert(std::gcd(-12, 18) == 6);
static_assert(std::gcd(0, 0) == 0);
static_assert(std::is_same_v<decltype(std::gcd(I{}, U{})), U>);
static_assert(std::is_same_v<decltype(std::gcd(U{}, I{})), U>);

int main() {
    for (int i : {-1, 1}) {
        if (std::gcd(i * 36, 0) != 36 || std::gcd(0, i * 36) != 36) return __LINE__;
        for (int j : {-1, 1}) {
            if (std::gcd(i * 84, j * 54) != 6 || std::gcd(j * 54, i * 84) != 6) return __LINE__;
            if (std::gcd(i * 13, j * 29) != 1) return __LINE__;
        }
    }
    I low = std::numeric_limits<I>::min();
    if (std::gcd(low, U{0}) != (U{1} << 63) || std::gcd(U{8}, low) != 8) return __LINE__;
    return 0;
}
