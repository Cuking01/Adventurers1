// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/strings/basic.string/string.modifiers/string_insert/iter_iter_iter.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <string>

bool check(std::string s, unsigned at, unsigned count, const char* expected) {
    const char* src = "ABCDEFGHIJKLMNOPQRST";
    auto it = s.insert(s.cbegin() + at, src, src + count);
    return it == s.begin() + at && s == expected && !s.data()[s.size()];
}

int main() {
    if (!check("", 0, 0, "") || !check("", 0, 1, "A")) return __LINE__;
    if (!check("12345", 0, 1, "A12345") || !check("12345", 5, 3, "12345ABC")) return __LINE__;
    if (!check("12345", 2, 0, "12345")) return __LINE__;
    if (!check("12345", 2, 20, "12ABCDEFGHIJKLMNOPQRST345")) return __LINE__;
    return 0;
}
