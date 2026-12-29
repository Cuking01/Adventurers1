// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/containers/associative/map/map.modifiers/insert_or_assign.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <map>
#include <memory>
#include <utility>

int main() {
    std::map<int, std::unique_ptr<int>> data;
    for (int i = 0; i < 8; i += 2) data.try_emplace(i, std::make_unique<int>(-1));
    for (int i = 0; i < 8; i += 2) {
        auto fresh = std::make_unique<int>(i + 1);
        auto r = data.insert_or_assign(i, std::move(fresh));
        if (r.second || fresh || data.size() != 4) return __LINE__;
        if (r.first->first != i || *r.first->second != i + 1) return __LINE__;
    }
    int extra[] = {-1, 3, 117};
    for (int k : extra) {
        auto r = data.insert_or_assign(int(k), std::make_unique<int>(k + 5));
        if (!r.second || r.first->first != k || *r.first->second != k + 5) return __LINE__;
    }
    return data.size() == 7 ? 0 : __LINE__;
}
