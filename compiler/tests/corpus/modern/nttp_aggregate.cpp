// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/ctad.cpp, GH64347.
#include <type_traits>

template<class X, class Y> struct Pair { X left; Y right; };
template<Pair P> constexpr int digits() { return P.left * 10 + P.right; }
template<Pair P> struct Key {};

static_assert(digits<Pair(3, 1)>() == 31);
static_assert(std::is_same_v<Key<Pair(4, 2)>, Key<Pair{4, 2}>>);
int main() { return digits<Pair(4, 2)>(); }
