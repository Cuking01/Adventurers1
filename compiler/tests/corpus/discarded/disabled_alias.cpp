#include <type_traits>
template <class T> int choose(T value) {
    if constexpr (std::is_pointer_v<T>) {
        using Cell = std::enable_if_t<std::is_pointer_v<T>, int>;
        Cell a = *value;
        return a * 4;
    } else
        return value;
}
int main() {
    int x = 5;
    return choose(&x) + choose(x);
}
