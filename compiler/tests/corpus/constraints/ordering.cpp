#include <concepts>
template <class T, class U = T>
concept Equal = std::same_as<T, U>;
template <class T>
    requires Equal<T>
constexpr int f(T) {
    return 1;
}
template <class T>
    requires Equal<T, T> && std::integral<T>
constexpr int f(T) {
    return 2;
}
template <class T>
    requires(T::enabled)
constexpr int test(T) {
    return 1;
}
template <class T> constexpr int test(T) {
    return 2;
}
template <class T>
    requires true
constexpr int test(T*) {
    return 3;
}
template <class T>
    requires true
constexpr int pick(T) {
    return 1;
}
template <class T> constexpr int pick(T*) {
    return 2;
}
template <class T>
    requires false
int explicitPick(T) {
    return 1;
}
template <class T> int explicitPick(T) {
    return 2;
}
template <> int explicitPick(int) {
    return 3;
}
static_assert(f(1) == 2 && f(1.5) == 1 && test(1) == 2);
int main() {
    int n = 0;
    return f(n) + test(&n) + pick(&n) + explicitPick(n);
}
