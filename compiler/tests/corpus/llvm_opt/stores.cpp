// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from SimplifyCFG/merge-cond-stores.ll at llvmorg-18.1.8. See README.md.
void update(int* p, bool a, bool b, bool c, bool d) {
    if (a) *p = 0;
    if (b) *p = 1;
    if (c) *p = 2;
    if (d) *p = 3;
}

void alias(int* p, const int* q, bool a) {
    if (a) *p = 0;
    if (*q) *p = 1;
}

int main() {
    for (int flags = 0; flags < 16; ++flags) {
        int tag = -1;
        update(flags ? &tag : nullptr, flags & 1, flags & 2, flags & 4, flags & 8);
        int expected = -1;
        for (int n = flags; n; n /= 2) ++expected;
        if (tag != expected) return __LINE__;
    }
    for (int i = 0; i < 16; ++i) {
        bool a = i & 1, same = i & 2;
        int x = i & 4, y = i & 8;
        int written = a ? 0 : x;
        int expected = (same ? written : y) ? 1 : written;
        alias(&x, same ? &x : &y, a);
        if (x != expected || y != (i & 8)) return __LINE__;
    }
    return 0;
}
