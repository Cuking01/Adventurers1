#include <type_traits>
struct Cost {
    static constexpr int amount = 6;
};
template <int N> constexpr int twice() {
    return 2 * N;
}
template <class T> constexpr int get() {
    if constexpr (std::is_same_v<T, int>)
        return 9;
    else
        return twice<T::amount>();
}
static_assert(get<int>() == 9);
int main() {
    return get<int>() + get<Cost>();
}
