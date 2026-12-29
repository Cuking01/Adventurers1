// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from InstCombine/rotate.ll at llvmorg-18.1.8. See README.md.
using U = unsigned long long;

U rotate(U x, int n) { return (x >> (64 - n)) | (x << n); }
U recover(U x, unsigned n) { return (x >> n) | (x << (64 - n)); }

int main() {
    const U values[] = {0, 1, ~0ULL, 1ULL << 63, 0x123456789abcdef0ULL};
    for (U x : values) {
        U expected = x;
        for (int n = 1; n < 64; ++n) {
            const U high = expected >> 63;
            expected = expected * 2 + high;
            U result = rotate(x, n);
            if (result != expected || recover(result, n) != x) return __LINE__;
            if (n == 11 && result != ((x >> 53) | (x << 11))) return __LINE__;
            // Opposite shifts of distinct values are a funnel, not rotation.
            if (((~x >> (64 - n)) | (x << n)) == result) return __LINE__;
        }
    }
    return 0;
}
