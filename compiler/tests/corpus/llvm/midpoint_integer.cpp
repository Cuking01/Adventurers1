// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/numerics/numeric.ops/numeric.ops.midpoint/midpoint.integer.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <numeric>
#include <limits>
#include <cstdint>

static_assert(std::midpoint(1, 4) == 2);
static_assert(std::midpoint(4, 1) == 3);
static_assert(std::midpoint(-1, -4) == -2);
static_assert(std::midpoint(-4, -1) == -3);

int main() {
    using I = std::int64_t;
    using U = std::uint64_t;
    const I lo = std::numeric_limits<I>::min();
    const I hi = std::numeric_limits<I>::max();
    if (std::midpoint(lo, hi) != -1 || std::midpoint(hi, lo) != 0) return __LINE__;
    if (std::midpoint(lo, lo) != lo || std::midpoint(hi, hi) != hi) return __LINE__;
    if (std::midpoint(lo, lo + 3) != lo + 1 || std::midpoint(hi, hi - 3) != hi - 1) return __LINE__;
    const U top = std::numeric_limits<U>::max();
    if (std::midpoint(U{0}, top) != top / 2 || std::midpoint(top, U{0}) != top / 2 + 1) return __LINE__;
    return 0;
}
