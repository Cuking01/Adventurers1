// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/containers/container.adaptors/queue/queue.cons/deduct.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <deque>
#include <queue>
#include <type_traits>

int main() {
    std::deque<int> values{12, 3, 4};
    std::queue q(values);
    static_assert(std::is_same_v<decltype(q), std::queue<int, std::deque<int>>>);
    std::queue copy(q);
    static_assert(std::is_same_v<decltype(copy), decltype(q)>);
    if (copy.size() != values.size() || copy.back() != values.back()) return __LINE__;
    q.pop();
    if (q.front() != 3 || copy.front() != 12) return __LINE__;
    return 0;
}
