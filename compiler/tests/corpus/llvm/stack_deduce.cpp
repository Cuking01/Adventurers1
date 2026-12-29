// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/containers/container.adaptors/stack/stack.cons/deduct.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <stack>
#include <type_traits>
#include <vector>

int main() {
    std::vector<int> values{10, 2, 9};
    std::stack stack(values);
    static_assert(std::is_same_v<decltype(stack), std::stack<int, std::vector<int>>>);
    std::stack copy(stack);
    static_assert(std::is_same_v<decltype(copy), decltype(stack)>);
    if (copy.size() != values.size() || copy.top() != values.back()) return __LINE__;
    stack.pop();
    if (copy.top() != 9 || stack.top() != 2) return __LINE__;
    return 0;
}
