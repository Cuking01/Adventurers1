// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from libcxx vector.modifiers/push_back.pass.cpp (llvmorg-18.1.8, see README.md).
#include <vector>
int main() {
    std::vector<int> v;
    for (int i = 0; i < 5; ++i) {
        const int value = i;
        v.push_back(value);
        if (v.size() != i + 1) return __LINE__;
        for (int j = 0; j <= i; ++j)
            if (v[j] != j || &v[j] != v.data() + j) return __LINE__;
    }
    while (v.size() != v.capacity()) v.push_back(-1);
    const auto n = v.size();
    v.push_back(v[3]);
    if (v.size() != n + 1 || v[n] != 3) return __LINE__;
    return 0;
}
