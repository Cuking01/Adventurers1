// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/containers/associative/map/map.modifiers/erase_iter.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <iterator>
#include <map>

int main() {
    std::map<int, double> values;
    int keys[8]{};
    for (int i = 0; i < 8; ++i) {
        keys[i] = i + 1;
        values.emplace(keys[i], keys[i] + 0.5);
    }
    const int order[] = {3, 0, 5, 1, 2, 2, 0, 0};
    int count = 8;
    for (int pos : order) {
        auto next = values.erase(std::next(values.cbegin(), pos));
        --count;
        for (int i = pos; i < count; ++i) keys[i] = keys[i + 1];
        if (int(values.size()) != count || next != std::next(values.begin(), pos)) return __LINE__;
        int i = 0;
        for (const auto& item : values) {
            if (item.first != keys[i] || item.second != keys[i] + 0.5) return __LINE__;
            ++i;
        }
    }
    return values.empty() ? 0 : __LINE__;
}
