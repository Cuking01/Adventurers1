// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/algorithms/alg.modifying.operations/alg.rotate/rotate_copy.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <algorithm>

int main() {
    const int source[] = {0, 1, 2, 3};
    for (int n = 0; n <= 4; ++n) {
        for (int cut = 0; cut <= n; ++cut) {
            int out[] = {-1, -1, -1, -1, -1};
            auto next = std::rotate_copy(source, source + cut, source + n, out);
            if (next != out + n || *next != -1) return __LINE__;
            for (int i = 0; i < n; ++i)
                if (out[i] != (i + cut) % n) return __LINE__;
        }
    }
    return 0;
}
