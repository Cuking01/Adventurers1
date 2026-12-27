#include <type_traits>
#include <utility>

template <class T, T... I> constexpr int digits(std::integer_sequence<T, I...>) {
    int n = 0;
    ((n = n * 10 + I), ...);
    return n;
}
template <std::size_t... I> int total(int* v, std::index_sequence<I...>) {
    return (0 + ... + v[I]);
}
static_assert(std::is_same_v<std::make_index_sequence<0>, std::index_sequence<>>);
static_assert(std::is_same_v<std::make_integer_sequence<int, 5>, std::integer_sequence<int, 0, 1, 2, 3, 4>>);
static_assert(std::make_index_sequence<256>::size() == 256);
static_assert(digits(std::make_integer_sequence<int, 4>{}) == 123);
int main() {
    int v[3] = {42, 12, 7};
    return total(v, std::index_sequence_for<bool, double, int>{}) +
           digits(std::integer_sequence<int, 5, 1, 4>{});
}
