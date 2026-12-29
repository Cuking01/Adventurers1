// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/numerics/numeric.ops/numeric.ops.midpoint/midpoint.pointer.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <numeric>
#include <type_traits>

struct Record { int id, count; };
int main() {
    Record items[16]{};
    if (std::midpoint(items, items) != items) return __LINE__;
    if (std::midpoint(items, items + 10) != items + 5) return __LINE__;
    if (std::midpoint(items, items + 11) != items + 5) return __LINE__;
    if (std::midpoint(items + 11, items) != items + 6) return __LINE__;
    const Record* p = items;
    static_assert(std::is_same_v<decltype(std::midpoint(p, p)), const Record*>);
    if (std::midpoint(p + 9, p) != p + 5 || std::midpoint(p, p + 9) != p + 4) return __LINE__;
    return 0;
}
