// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from libcxx bitops.rot/rotl.pass.cpp (llvmorg-18.1.8, see README.md).
#include <bit>
constexpr auto top = 1ULL << 63;
constexpr auto full = ~0ULL;
static_assert(std::rotl(full - 1, 3) == full - 8);
static_assert(std::rotl(full - 1, -1) == full - top);
static_assert(std::rotl(1ULL, 64) == 1);
int main() {
    for (int shift = 0; shift != 64; ++shift) {
        auto left = full - (1ULL << shift);
        auto right = full - (top >> shift);
        if (std::rotl(full - 1, shift) != left) return __LINE__;
        if (std::rotl(full - 1, -1 - shift) != right) return __LINE__;
        if (std::rotl(full - 1, shift - 128) != left) return __LINE__;
        if (std::rotl(full - 1, 127 - shift) != right) return __LINE__;
    }
    return 0;
}
