#include <type_traits>

template<class... Args, class F> constexpr int apply(F&& f, Args... args);
template<class... A, class Fn> constexpr int apply(Fn&& f, A... values) {
    return static_cast<Fn&&>(f)(values...);
}
struct Add {
    constexpr int operator()(int i, int j) const { return i + j; }
};
struct Multiply {
    constexpr int operator()(int i, int j) const { return i * j; }
};

template<class... Args, class U = int>
constexpr U first(U x = U{7}, Args... args) { return x + (0 + ... + args); }
template<class... A, class U, int N>
constexpr int length(const U (&a)[N], A... rest) {
    return N + int(a[N - 1]) + sizeof...(rest);
}

constexpr int a[] = {2, 3, 5};
static_assert(length(a, 4, 6) == 10);
static_assert(first() == 7);
static_assert(std::is_same_v<decltype(first(0.5, 3)), double>);
static_assert(first<int>(1.5, 3.0) == 4.5);
static_assert(apply(Add{}, 3, 4) == 7);
static_assert(apply(Multiply{}, 3, 4) == 12);

int main() {
    Add add;
    auto sub = [](int x, int y) { return x - y; };
    return apply(add, 10, 4) + apply(Multiply{}, 3, 5) + apply(sub, 10, 4)
         + apply([]{ return 7; }) + int(first(1.5, 2));
}
