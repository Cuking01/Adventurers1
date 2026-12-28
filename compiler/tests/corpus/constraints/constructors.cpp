#include <concepts>
#include <type_traits>
template <class T> struct A {
    int n;
    constexpr A()
        requires std::signed_integral<T>
        : n(4) {}
    constexpr A()
        requires std::integral<T>
        : n(2) {}
    constexpr A(int v)
        requires std::floating_point<T>
        : n(v) {}
};
static_assert(std::is_default_constructible_v<A<int>> && !std::is_default_constructible_v<A<double>>);
static_assert(std::is_constructible_v<A<double>, int> && !std::is_constructible_v<A<int>, int>);
static_assert(A<int>().n == 4 && A<unsigned>().n == 2 && A<double>(7).n == 7);
template <class T> struct B {
    int n;
    template <class U>
    constexpr B(U x)
        requires std::integral<U>
        : n{x} {}
};
template <class T> struct Closed {
    constexpr Closed()
        requires false
    {}
};
template <class T>
concept CanMake = requires { Closed<T>{}; };
static_assert(!CanMake<int> && !std::is_default_constructible_v<Closed<int>>);
static_assert(B<int>{9}.n == 9);
int main() {
    A<int> a;
    A<unsigned> b;
    A<double> c{3};
    return 4 * a.n + 2 * b.n + c.n;
}
