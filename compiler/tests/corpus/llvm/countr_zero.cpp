// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from libcxx bitops.count/countr_zero.pass.cpp (llvmorg-18.1.8, see README.md).
#include <bit>
static_assert(std::countr_zero(0ULL) == 64);
static_assert(std::countr_zero(126ULL) == 1);
static_assert(std::countr_zero(1ULL << 63) == 63);
int main() {
    int expected[] = {64, 0, 1, 0, 2, 0, 1, 0, 3, 0};
    for (int i = 0; i != 10; ++i)
        if (std::countr_zero(static_cast<unsigned long long>(i)) != expected[i]) return __LINE__;
    for (int i = 0; i != 64; ++i) {
        if (std::countr_zero(1ULL << i) != i) return __LINE__;
        if (std::countr_zero(3ULL << i) != i) return __LINE__;
    }
    return 0;
}
