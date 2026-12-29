// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/containers/sequences/deque/deque.modifiers/erase_iter_iter.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <deque>
#include <iterator>

int main() {
    const int starts[] = {0, 5, 0, 8, 2, 0};
    const int lengths[] = {0, 0, 3, 2, 5, 10};
    for (int i = 0; i < 6; ++i) {
        std::deque<int> q;
        for (int j = -2; j < 10; ++j) q.push_back(j);
        q.pop_front();
        q.pop_front();
        int start = starts[i];
        int n = lengths[i];
        auto next = q.erase(q.cbegin() + start, q.cbegin() + (start + n));
        if (next != q.begin() + start || int(q.size()) != 10 - n) return __LINE__;
        if (std::distance(q.begin(), q.end()) != 10 - n) return __LINE__;
        for (int j = 0; j < 10 - n; ++j)
            if (q[j] != (j < start ? j : j + n)) return __LINE__;
    }
    return 0;
}
