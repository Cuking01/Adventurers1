// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/cxx0x-deleted-default-ctor.cpp.
#include <type_traits>

struct Nontrivial {
    Nontrivial();
    Nontrivial(const Nontrivial&);
    Nontrivial& operator=(const Nontrivial&);
    ~Nontrivial();
};
union Bad { Nontrivial nt; };
union ReadOnly { const int a; const int b; };
union Good { const int a; int b; };
static_assert(!std::is_default_constructible_v<Bad>);
static_assert(!std::is_destructible_v<Bad>);
static_assert(!std::is_copy_constructible_v<Bad>);
static_assert(!std::is_copy_assignable_v<Bad>);
static_assert(!std::is_default_constructible_v<ReadOnly>);

struct NeedsDefault { int x; NeedsDefault() : x(7) {} };
struct NeedsCopy { int x; NeedsCopy(const NeedsCopy&); };
struct NeedsAssignment { NeedsAssignment& operator=(const NeedsAssignment&); };
struct NeedsDestruction { ~NeedsDestruction(); };
template<class T> union Holder { T values[2]; int index; };
static_assert(!std::is_default_constructible_v<Holder<NeedsDefault>>);
static_assert(!std::is_copy_constructible_v<Holder<NeedsCopy>>);
static_assert(!std::is_copy_assignable_v<Holder<NeedsAssignment>>);
static_assert(!std::is_destructible_v<Holder<NeedsDestruction>>);
static_assert(std::is_copy_constructible_v<Holder<NeedsDefault>>);
static_assert(std::is_copy_assignable_v<Holder<NeedsDestruction>>);
int main() {
    Good g{0};
    g.b = 42;
    return g.b;
}
