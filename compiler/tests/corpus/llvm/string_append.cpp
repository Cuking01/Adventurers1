// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/strings/basic.string/string.modifiers/string_append/pointer_size.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <string>

int main() {
    const char* text = "12345678901234567890";
    const int lengths[] = {0, 1, 3, 4, 5, 10, 20};
    for (int n : lengths) {
        std::string s(text, 5);
        auto& r = s.append(text, n);
        if (&r != &s || int(s.size()) != 5 + n || s.c_str()[s.size()] != 0) return __LINE__;
        for (int i = 0; i < n; ++i)
            if (s[5 + i] != text[i]) return __LINE__;
    }
    std::string block("123/");
    for (int i = 0; i < 3; ++i) block.append(block.data(), block.size());
    if (block.size() != 32) return __LINE__;
    for (int i = 0; i < 32; ++i)
        if (block[i] != "123/"[i % 4]) return __LINE__;
    return 0;
}
