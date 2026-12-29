// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/utilities/any/any.nonmembers/any.cast/any_cast_pointer.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <any>
#include <type_traits>

struct Record { int n; };
struct Unique {
    Unique(const Unique&) = delete;
};
int twice(int n) { return 2 * n; }

int main() {
    std::any a;
    const std::any& view = a;
    static_assert(std::is_same_v<decltype(std::any_cast<int>(&a)), int*>);
    static_assert(std::is_same_v<decltype(std::any_cast<const int>(&a)), const int*>);
    static_assert(std::is_same_v<decltype(std::any_cast<int>(&view)), const int*>);
    const std::any* empty = nullptr;
    if (std::any_cast<int>(empty) || std::any_cast<int>(&a)) return __LINE__;
    a = Record{42};
    if (std::any_cast<Unique>(&a) || std::any_cast<Record*>(&view)) return __LINE__;
    Record* p = std::any_cast<Record>(&a);
    if (!p || p->n != 42) return __LINE__;
    p->n = 999;
    if (p != std::any_cast<const Record>(&a) || p != std::any_cast<Record>(&view)) return __LINE__;
    if (std::any_cast<const Record>(&view)->n != 999) return __LINE__;
    a = &twice;
    using Fn = int(int);
    if (std::any_cast<Fn>(&a) || std::any_cast<Fn*>(a) != &twice) return __LINE__;
    return 0;
}
