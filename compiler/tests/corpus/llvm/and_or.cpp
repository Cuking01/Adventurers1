// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvm/test/Transforms/InstCombine/and-or.ll (llvmorg-18.1.8, see README.md).
int check(unsigned a, unsigned b) {
    const unsigned v = (a & 1u) | b;
    if ((((b | a) & 1u) | (b & ~1u)) != v) return __LINE__;
    if ((((a | b) & 1u) | (~1u & b)) != v) return __LINE__;
    if (((b & ~1u) | (1u & (a | b))) != v) return __LINE__;
    if (((~1u & b) | (1u & (b | a))) != v) return __LINE__;
    if ((((b | a) & 1u) | (b & ~3u)) != (v & ~2u)) return __LINE__;
    return 0;
}
int main() {
    for (unsigned a = 0; a != 16; ++a)
        for (unsigned b = 0; b != 16; ++b)
            if (int failed = check(a, b)) return failed;
    return check(~0u, ~1u);
}
