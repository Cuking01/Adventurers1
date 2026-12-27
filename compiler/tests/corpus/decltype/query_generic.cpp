#include <type_traits>
int main() {
    auto f = [](auto v) {
        using T = decltype(v);
        if constexpr (std::is_same_v<T, double>)
            return 7;
        else
            return 2;
    };
    return f(3) * 10 + f(1.2);
}
