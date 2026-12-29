// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/utilities/any/any.nonmembers/any.cast/any_cast_reference.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <any>
#include <utility>

int copies, moves;
struct Value {
    int n;
    explicit Value(int x) : n(x) {}
    Value(const Value& other) : n(other.n) { ++copies; }
    Value(Value&& other) : n(other.n) { ++moves; }
};
int main() {
    std::any a(std::in_place_type<Value>, 42);
    const std::any& ca = a;
    copies = moves = 0;
    auto& v = std::any_cast<Value&>(a);
    auto& cv = std::any_cast<const Value&>(ca);
    if (v.n != 42 || &cv != &v) return __LINE__;
    v.n = 19;
    auto&& r = std::any_cast<Value&&>(std::move(a));
    const auto& cr = std::any_cast<const Value&>(std::move(ca));
    if (cr.n != 19 || &r != &v || &cr != &v) return __LINE__;
    if (copies || moves || std::any_cast<Value&>(a).n != 19) return __LINE__;
    return 0;
}
