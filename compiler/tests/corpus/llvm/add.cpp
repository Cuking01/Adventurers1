// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvm/test/Transforms/InstCombine/add.ll (llvmorg-18.1.8, see README.md).
int check(int a, int b) {
    bool x = a < b, y = a != 0;
    int z = x, s = -int(x);
    if (z + s != 0 || s + z != 0) return __LINE__;
    if (z + z != (x ? 2 : 0) || s + s != (x ? -2 : 0)) return __LINE__;
    if (z + -int(!x) != (x ? 1 : -1)) return __LINE__;
    if (z + -int(y) != ((x == y) ? 0 : (x ? 1 : -1))) return __LINE__;
    return 0;
}
int main() {
    for (int a = -2; a <= 2; ++a)
        for (int b = -2; b <= 2; ++b)
            if (int failed = check(a, b)) return failed;
    return 0;
}
