// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/utilities/smartptr/unique.ptr/unique.ptr.special/cmp.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <memory>
#include <functional>

struct Keep { void operator()(const int*) const {} };
int main() {
    int data[] = {1, 2, 3};
    std::unique_ptr<int, Keep> a(data);
    std::unique_ptr<const int, Keep> b(data + 2);
    std::unique_ptr<int[], Keep> c(data + 1);
    if (a == b || !(a != b) || a == nullptr || nullptr == b) return __LINE__;
    if (!(a < b) || !(a <= b) || !(b > a) || !(b >= a)) return __LINE__;
    if (a > c || c >= b || !(a < c) || !(c < b)) return __LINE__;
    if ((nullptr < a) != (a > nullptr) || (nullptr <= b) != (b >= nullptr)) return __LINE__;
    std::unique_ptr<int, Keep> empty;
    if (empty < nullptr || nullptr > empty || !(empty >= nullptr)) return __LINE__;
    if (std::hash<decltype(a)>{}(a) != std::hash<int*>{}(a.get())) return __LINE__;
    if (std::hash<decltype(c)>{}(c) != std::hash<int*>{}(c.get())) return __LINE__;
    return 0;
}
