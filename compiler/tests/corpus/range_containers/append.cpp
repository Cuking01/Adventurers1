// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/containers/sequences/vector/vector.modifiers/append_range.pass.cpp.
// See README.md for changes and ../llvm/ for the license and notices.
#include <iterator>
#include <memory>
#include <ranges>
#include <vector>

bool exercise(bool spare) {
    int incoming[] = {-1, -2, -3, -4, -5, -6, -7, -8, -9, -10};
    std::vector<int> v{1, 2, 3, 4, 5, 6, 7, 8};
    if (spare) v.reserve(24);
    auto old = v.data();
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_containers_ranges)
    v.append_range(incoming);
#else
    v.insert(v.end(), incoming, incoming + 10);
#endif
    if (v.size() != 18 || (spare && old != v.data())) return false;
    for (int i = 0; i < 8; ++i) if (v[i] != i + 1) return false;
    for (int i = 0; i < 10; ++i) if (v[i + 8] != incoming[i]) return false;
    return true;
}
int main() {
    if (!exercise(false) || !exercise(true)) return __LINE__;
    std::unique_ptr<int> items[]{std::make_unique<int>(8), std::make_unique<int>(11)};
    auto first = std::make_move_iterator(items);
    auto last = std::make_move_iterator(items + 2);
    std::vector<std::unique_ptr<int>> moved;
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_containers_ranges)
    moved.append_range(std::ranges::subrange(first, last));
#else
    moved.insert(moved.end(), first, last);
#endif
    if (items[0] || items[1] || moved.size() != 2 || *moved[0] + *moved[1] != 19) return __LINE__;
    return 0;
}
