// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/cxx0x-nontrivial-union.cpp, GH48416.
#include <type_traits>
struct Counter {
    int x;
    constexpr Counter() : x(10) {}
};
union Empty { int id; Counter value; };
union Scalar { int id = 32; Counter value; };
union Object { int id; Counter value{}; };
static_assert(!std::is_default_constructible_v<Empty>);
static_assert(Scalar().id == 32);
static_assert(Object().value.x == 10);
int main() {
    Scalar a;
    Object b;
    return a.id + b.value.x;
}
