// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/containers/sequences/deque/deque.modifiers/prepend_range.pass.cpp.
// See README.md for changes and ../llvm/ for the license and notices.
#include <deque>
#include <ranges>

int main() {
    int first[] = {1, 7, 2, 7, 3};
    auto prefix = first | std::views::filter([](int x) { return x < 7; });
    int second[] = {4, 5};
    std::deque<int> d{6, 7};
    auto saved = &d[1];
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_containers_ranges)
    d.prepend_range(second);
    d.prepend_range(prefix);
#else
    d.insert(d.begin(), second, second + 2);
    d.insert(d.begin(), prefix.begin(), prefix.end());
#endif
    if (d.size() != 7 || saved != &d[6]) return __LINE__;
    for (int i = 0; i < 7; ++i) if (d[i] != i + 1) return __LINE__;
    return 0;
}
