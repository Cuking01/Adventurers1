// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/algorithms/alg.modifying.operations/alg.unique/unique_copy.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <algorithm>

int main() {
    const int source[] = {0, 1, 2, 2, 4, 4, 4, 1};
    for (int n = 0; n <= 8; ++n) {
        int result[9]{};
        auto tail = std::unique_copy(source, source + n, result);
        int count = 0;
        for (int i = 0; i < n; ++i) {
            if (i && source[i - 1] == source[i]) continue;
            if (result[count++] != source[i]) return __LINE__;
        }
        if (tail != result + count) return __LINE__;
    }
    return 0;
}
