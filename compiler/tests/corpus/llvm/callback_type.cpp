// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/utilities/function.objects/func.wrap/func.wrap.func/func.wrap.func.targ/target_type.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <functional>
#include <typeinfo>

struct Increment { int operator()(int n) const { return n + 1; } };
int main() {
    std::function<int(int)> fn;
    if (fn.target_type() != typeid(void)) return __LINE__;
    fn = Increment{};
    if (fn.target_type() != typeid(Increment)) return __LINE__;
    auto copy = fn;
    fn = nullptr;
    if (fn.target_type() != typeid(void) || copy.target_type() != typeid(Increment)) return __LINE__;
    return 0;
}
