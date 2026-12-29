// Adapted from Tony Jiang's LLVM test-suite Misc/revertBits.c.
// See README.md for changes. SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
using U = unsigned long long;
U reverse(U x) {
    x = ((x & 0x5555555555555555ULL) << 1) | ((x >> 1) & 0x5555555555555555ULL);
    x = ((x & 0x3333333333333333ULL) << 2) | ((x >> 2) & 0x3333333333333333ULL);
    x = ((x & 0x0f0f0f0f0f0f0f0fULL) << 4) | ((x >> 4) & 0x0f0f0f0f0f0f0f0fULL);
    x = ((x & 0x00ff00ff00ff00ffULL) << 8) | ((x >> 8) & 0x00ff00ff00ff00ffULL);
    x = ((x & 0x0000ffff0000ffffULL) << 16) | ((x >> 16) & 0x0000ffff0000ffffULL);
    return (x << 32) | (x >> 32);
}

int main() {
    for (int i = 0; i < 64; ++i) {
        U single = 1ULL << i;
        if (reverse(single) != (1ULL << (63 - i))) return 1;
        if (reverse(~single) != ~(1ULL << (63 - i))) return 2;
    }
    U x = 0x0123456789abcdefULL;
    for (int i = 0; i != 12; ++i) {
        U expected = 0;
        for (int j = 0; j != 64; ++j) expected = (expected << 1) | ((x >> j) & 1);
        if (reverse(x) != expected || reverse(expected) != x) return 3;
        x = x + (x << 9) + i;
    }
    return 0;
}
