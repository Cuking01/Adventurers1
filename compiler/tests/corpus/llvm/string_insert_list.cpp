// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/strings/basic.string/string.modifiers/string_insert/iter_initializer_list.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <string>

int main() {
    std::string s("123456");
    auto i = s.insert(s.cbegin() + 3, {'a', 'b', 'c'});
    if (i != s.begin() + 3 || s != "123abc456") return __LINE__;
    auto j = s.insert(s.cbegin() + 6, {'a', 'a', 'a', 'a', 'a', 'a', 'a', 'a',
                                       'a', 'a', 'a', 'a', 'a', 'a', 'a', 'a'});
    if (j != s.begin() + 6 || s != "123abcaaaaaaaaaaaaaaaa456") return __LINE__;
    auto k = s.insert(s.cend(), {});
    if (k != s.end() || s.size() != 25) return __LINE__;
    return 0;
}
