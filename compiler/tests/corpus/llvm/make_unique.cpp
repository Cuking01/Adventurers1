// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/utilities/smartptr/unique.ptr/unique.ptr.create/make_unique.single.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <memory>
#include <string>

int main() {
    auto n = std::make_unique<int>(1);
    if (*n != 1) return __LINE__;
    n = std::make_unique<int>();
    if (*n != 0) return __LINE__;
    auto s = std::make_unique<std::string>("Meow!");
    if (*s != "Meow!") return __LINE__;
    s = std::make_unique<std::string>();
    if (!s->empty()) return __LINE__;
    s = std::make_unique<std::string>(6, 'z');
    if (*s != "zzzzzz") return __LINE__;
    return 0;
}
