// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/cxx0x-deleted-default-ctor.cpp.
#include <type_traits>
struct Trivial { int x; };
struct Nontrivial { int x; Nontrivial() : x(7) {} };
struct Bad { const Trivial data; };
struct Good { const Nontrivial data; };
struct NoRef { int& ref; };
struct WithRef { int item = 5; int& ref = item; };
static_assert(!std::is_default_constructible_v<Bad>);
static_assert(std::is_default_constructible_v<Good>);
static_assert(!std::is_default_constructible_v<NoRef>);
static_assert(std::is_default_constructible_v<WithRef>);
int main() {
    Good good;
    WithRef alias;
    alias.ref += 30;
    return good.data.x + alias.item;
}
