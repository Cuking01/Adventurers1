// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/containers/unord/unord.map/unord.map.modifiers/erase_key.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <unordered_map>

int main() {
    std::unordered_map<int, int> m{{1, 11}, {2, 22}, {3, 33}, {4, 44}, {1, 11}, {2, 22}};
    if (m.erase(5) || m.size() != 4) return __LINE__;
    int order[] = {2, 4, 1, 3};
    for (int i = 0; i < 4; ++i) {
        int k = order[i];
        if (m.erase(k) != 1 || m.erase(k) != 0) return __LINE__;
        if (m.count(k) != 0 || int(m.size()) != 3 - i) return __LINE__;
        for (int j = i + 1; j < 4; ++j)
            if (m.at(order[j]) != 11 * order[j]) return __LINE__;
    }
    return 0;
}
