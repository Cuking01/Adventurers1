// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/containers/sequences/deque/deque.modifiers/push_front.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <deque>
#include <iterator>

int main() {
    const int offsets[] = {0, 1, 7, 8};
    const int sizes[] = {0, 7, 8, 9};
    for (int test = 0; test < 4; ++test) {
        std::deque<int> q;
        int offset = offsets[test];
        int n = sizes[test];
        for (int j = -offset; j < n; ++j) q.push_back(j);
        while (offset-- > 0) q.pop_front();
        const int first = 71;
        q.push_front(first);
        if (int(q.size()) != n + 1 || std::distance(q.begin(), q.end()) != n + 1) return __LINE__;
        auto pos = q.begin();
        if (*pos != first) return __LINE__;
        for (int j = 0; j < n; ++j)
            if (*++pos != j) return __LINE__;
    }
    return 0;
}
