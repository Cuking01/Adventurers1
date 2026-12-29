// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/containers/container.adaptors/priority.queue/priqueue.cons/deduct.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <deque>
#include <functional>
#include <queue>
#include <type_traits>
#include <vector>

int main() {
    std::vector<int> v{20, 6, 28};
    std::priority_queue low(std::greater<int>{}, v);
    using Min = std::priority_queue<int, std::vector<int>, std::greater<int>>;
    static_assert(std::is_same_v<decltype(low), Min>);
    if (low.size() != v.size() || low.top() != 6) return __LINE__;
    std::priority_queue high(v.begin(), v.end());
    static_assert(std::is_same_v<decltype(high), std::priority_queue<int>>);
    if (high.size() != v.size() || high.top() != 28) return __LINE__;
    std::priority_queue range(v.begin(), v.end(), std::greater<int>{});
    static_assert(std::is_same_v<decltype(range), Min>);
    if (range.size() != v.size() || range.top() != 6) return __LINE__;
    std::deque<int> more{3, 40};
    std::priority_queue both(v.begin(), v.end(), std::greater<int>{}, more);
    static_assert(std::is_same_v<decltype(both), std::priority_queue<int, std::deque<int>, std::greater<int>>>);
    if (both.size() != v.size() + more.size() || both.top() != 3) return __LINE__;
    return 0;
}
