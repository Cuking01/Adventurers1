#include <type_traits>
struct Reward {
    using base = int;
    int n;
};
template <class T> auto score(T x) {
    if constexpr (std::is_same_v<T, int>)
        return x + 2;
    else if constexpr (std::is_pointer_v<T>) {
        using Type = std::enable_if_t<std::is_pointer_v<T>, int>;
        Type n = *x;
        return n + 1;
    } else {
        using Type = typename T::base;
        return Type(x.n);
    }
}
int main() {
    int v = 4;
    return score(v) + score(&v) + score(Reward{10});
}
