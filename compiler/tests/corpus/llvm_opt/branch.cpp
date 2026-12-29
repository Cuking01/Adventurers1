// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from SimplifyCFG/branch-fold.ll at llvmorg-18.1.8. See README.md.
using U = unsigned long long;

void write_unless(int* p, bool a, bool b) {
    if (a && !b) return;
    *p = 123;
}

bool compare(U a, U b) {
    constexpr U low = (1ULL << 48) - 1;
    if ((a & low) == (b & low)) return false;
    if (((a >> 48) & 32767) < ((b >> 48) & 32767)) return false;
    return ((b >> 48) & 32767) >= ((a >> 48) & 32767);
}

int calls;
int join(bool first, bool second) {
    ++calls;
    int value = 0;
    if (first) {
        ++calls;
        if (second) return 4;
        value = 1;
    }
    return value;
}

int main() {
    for (unsigned i = 0; i < 4; ++i) {
        bool a = (i & 1) != 0, b = (i & 2) != 0;
        int cell = 42;
        write_unless(i == 1 ? nullptr : &cell, a, b);
        if (cell != (i == 1 ? 42 : 123)) return __LINE__;
        calls = 0;
        if (join(a, b) != (a ? (b ? 4 : 1) : 0)) return __LINE__;
        if (calls != 1 + int(a)) return __LINE__;
    }
    const U values[] = {0, 1, 1ULL << 48, 1ULL << 63, (1ULL << 63) + 1,
                        0x3210ffff0000ffffULL, 0xb2100000ffff0000ULL, ~0ULL};
    for (U a : values)
        for (U b : values) {
            U diff = a ^ b;
            bool expected = (diff & 0x7fff000000000000ULL) == 0 && (diff << 16) != 0;
            if (compare(a, b) != expected) return __LINE__;
        }
    return 0;
}
