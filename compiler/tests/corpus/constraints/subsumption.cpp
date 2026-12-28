#include <concepts>
namespace detail {
template <class T>
concept A = requires(T v) { v.a; };
template <class T>
concept B = requires(T v) { v.b; };
template <class T>
concept C = requires(T v) { v.c; };
template <class X>
concept Both = A<X> && B<X>;
template <class Y>
concept Either = B<Y> || C<Y>;
template <class X>
    requires(A<X> || Either<X>)
int f(X) {
    return 1;
}
template <class X>
    requires(A<X> && Either<X>)
int f(X) {
    return 2;
}
template <class X>
    requires Both<X>
int f(X) {
    return 4;
}
template <class T, class U>
    requires std::same_as<T, U>
int g(T, U) {
    return 1;
}
template <class T, class U>
    requires std::same_as<U, T> && A<T>
int g(T, U) {
    return 2;
}
} // namespace detail
struct One {
    int b;
};
struct Two {
    int a, c;
};
struct Three {
    int a, b, c;
};
int main() {
    return detail::f(One{}) + detail::f(Two{}) * 2 + detail::f(Three{}) * 4 + 8 * detail::g(Two{}, Two{}) +
           16 * detail::g(2, 4);
}
