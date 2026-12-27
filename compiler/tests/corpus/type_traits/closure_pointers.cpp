#include <type_traits>
int main() {
    auto f = [](int x) { return x; };
    auto generic = [](auto value) { return value; };
    int b = 2;
    auto read = [b]() { return b; };
    auto implicit = [=](int n) { return n + 1; };
    using F = decltype(f);
    using G = decltype(generic);
    static_assert(std::is_convertible_v<F, int (*)(int)>);
    static_assert(!std::is_convertible_v<F, int (*)(double)>);
    static_assert(!std::is_convertible_v<F, void (*)(int)>);
    static_assert(!std::is_convertible_v<F, int (*)()>);
    static_assert(std::is_convertible_v<G, int (*)(int)>);
    static_assert(std::is_convertible_v<G, double (*)(double)>);
    static_assert(!std::is_convertible_v<G, int (*)(double)>);
    static_assert(!std::is_convertible_v<decltype(read), int (*)()>);
    static_assert(!std::is_convertible_v<decltype(implicit), int (*)(int)>);
    int (*fn)(int) = generic;
    return fn(f(read()));
}
