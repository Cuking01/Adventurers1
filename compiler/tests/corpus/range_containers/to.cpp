// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/ranges/range.utility/range.utility.conv/to_std_containers.pass.cpp.
// See README.md for changes and ../llvm/ for the license and notices.
#include <deque>
#include <ranges>
#include <set>
#include <stack>
#include <string>
#include <unordered_set>
#include <vector>

int main() {
    int items[] = {4, 2, 4, 1};
    char letters[] = {'a', 'b', 'c'};
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_ranges_to_container)
    auto seq = std::ranges::to<std::vector<int>>(items);
    auto q = seq | std::ranges::to<std::deque<int>>();
    auto keys = std::ranges::to<std::set<int>>(q);
    auto table = std::ranges::to<std::unordered_set<int>>(keys);
    auto text = std::ranges::to<std::string>(std::ranges::subrange(letters, letters + 3));
    auto stack = std::ranges::to<std::stack<int>>(seq);
#else
    std::vector<int> seq(items, items + 4);
    std::deque<int> q(seq.begin(), seq.end());
    std::set<int> keys(q.begin(), q.end());
    std::unordered_set<int> table(keys.begin(), keys.end());
    std::string text(letters, 3);
    std::stack<int> stack(q);
#endif
    if (q.size() != 4 || q.front() != 4 || q.back() != 1 || stack.top() != 1) return __LINE__;
    if (keys.size() != 3 || table.size() != 3 || text != "abc") return __LINE__;
    for (int v : items) if (!table.contains(v)) return __LINE__;
    return 0;
}
