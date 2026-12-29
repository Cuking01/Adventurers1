// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/containers/sequences/vector/vector.modifiers/insert_range.pass.cpp.
// See README.md for changes and ../llvm/ for the license and notices.
#include <ranges>
#include <vector>

int main() {
    std::vector<int> v{1, 5};
    int part[]{2, 3, 4};
    int tail[]{6, 7};
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_containers_ranges)
    auto m = v.insert_range(v.cbegin() + 1, part);
#else
    auto m = v.insert(v.cbegin() + 1, part, part + 3);
#endif
    if (m != v.begin() + 1 || *m != 2 || v.size() != 5) return __LINE__;
    v.reserve(12);
    auto old = v.data();
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_containers_ranges)
    auto n = v.insert_range(v.cend(), tail);
#else
    auto n = v.insert(v.cend(), tail, tail + 2);
#endif
    if (old != v.data() || n != v.begin() + 5 || *n != 6) return __LINE__;
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_containers_ranges)
    auto z = v.insert_range(v.cbegin(), std::views::empty<int>);
#else
    auto z = v.insert(v.cbegin(), tail, tail);
#endif
    if (old != v.data() || z != v.begin() || v.size() != 7) return __LINE__;
    for (int i = 0; i < 7; ++i) if (v[i] != i + 1) return __LINE__;
    return 0;
}
