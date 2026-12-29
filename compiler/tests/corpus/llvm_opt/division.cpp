// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from InstCombine/div.ll at llvmorg-18.1.8. See README.md.
using U = unsigned long long;

int check(U x) {
    if (x / 8 != x >> 3) return __LINE__;
    if (x / ~0ULL != (x == ~0ULL)) return __LINE__;
    if (x / (0ULL - 16) / (0ULL - 4) != 0) return __LINE__;
    if ((x / 123 == 0) != (x < 123)) return __LINE__;
    if ((x / 10 == 2) != (20 <= x && x < 30)) return __LINE__;
    if (x <= 255) {
        if ((x / 123 == 2) != (246 <= x)) return __LINE__;
        if ((x / 123 != 2) != (x < 246)) return __LINE__;
    }
    constexpr U third = ~0ULL / 3;
    if ((x / third == 3) != (x == ~0ULL)) return __LINE__;
    if (x / (third + 1) == 3) return __LINE__;
    if ((x / (third + 1) == 2) != (x >= 2 * (third + 1))) return __LINE__;
    return 0;
}

int main() {
    const U values[] = {0, 1, 19, 20, 21, 29, 30, 31, 122, 123, 245, 246, 255, 256,
                        (1ULL << 63), 2 * (~0ULL / 3) + 1, 2 * (~0ULL / 3) + 2,
                        ~0ULL - 16, ~0ULL - 1, ~0ULL};
    for (U x : values)
        if (int failed = check(x)) return failed;
    return 0;
}
