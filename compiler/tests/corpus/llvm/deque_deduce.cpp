// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/containers/sequences/deque/deque.cons/deduct.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <deque>
#include <type_traits>

int main() {
    const int input[] = {10, 4, 9, 2};
    std::deque seq(input, input + 4);
    static_assert(std::is_same_v<decltype(seq), std::deque<int>>);
    if (seq.size() != 4) return __LINE__;
    for (int i = 0; i < 4; ++i) if (seq[i] != input[i]) return __LINE__;
    std::deque list{1, 2, 3};
    static_assert(std::is_same_v<decltype(list), std::deque<int>>);
    std::deque copy(list);
    if (copy.size() != 3 || copy.back() != 3) return __LINE__;
    return 0;
}
