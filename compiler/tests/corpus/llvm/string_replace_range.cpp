// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/strings/basic.string/string.modifiers/string_replace/iter_iter_pointer_size.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <string>

bool check(std::string s, unsigned at, unsigned removed, unsigned count, const char* expected) {
    auto n = s.size() + count - removed;
    auto& ref = s.replace(s.cbegin() + at, s.cbegin() + at + removed, "1234567890", count);
    return &ref == &s && s.size() == n && s == expected && !s.data()[n];
}

int main() {
    if (!check("", 0, 0, 0, "") || !check("", 0, 0, 4, "1234")) return __LINE__;
    if (!check("abcde", 0, 1, 10, "1234567890bcde")) return __LINE__;
    if (!check("abcde", 1, 3, 2, "a12e") || !check("abcde", 3, 2, 0, "abc")) return __LINE__;
    std::string s("xyz");
    s.replace(s.begin() + 1, s.end(), "a\0b", 3);
    if (s.size() != 4 || s[2] || s[3] != 'b') return __LINE__;
    return 0;
}
