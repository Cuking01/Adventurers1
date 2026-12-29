// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 over.match.oper/p3-2a.cpp, P2468R2.
namespace decision {
struct Limit { int n; };
template<class T> constexpr bool operator==(Limit x, T n) { return x.n == n; }
constexpr bool early(int n) { return n == Limit{n}; }
template<class U> constexpr bool operator!=(Limit x, U n) { return x.n != n; }
template<class X> concept Reverse = requires(X x) { 0 == x; };
static_assert(!Reverse<Limit>);
static_assert(early(4));
}

namespace different_heads {
struct Limit { int n; };
template<class T, class U = int> constexpr bool operator==(Limit a, T n) { return a.n == n; }
template<class T> constexpr bool operator!=(Limit a, T n) { return a.n != n; }
static_assert(7 == Limit{7});
}

namespace imported {
struct Key { int n; };
constexpr bool operator==(Key a, int n) { return a.n == n; }
namespace other {
constexpr bool operator!=(Key a, int n) { return a.n != n; }
}
constexpr bool early(int n) { return n == Key{n}; }
using other::operator!=;
template<class X> concept Reverse = requires(X x) { 0 == x; };
static_assert(!Reverse<Key>);
}

int main() {
    if (!decision::early(2) || !imported::early(5)) return 1;
    if (decision::Limit{1} != 1 || !(imported::Key{4} != 8)) return 2;
    return 7 == different_heads::Limit{7} ? 42 : 3;
}
