#include <type_traits>

template<unsigned Size> struct Board {};
template<class T, T N> constexpr T extent(int (&)[N]) { return N; }
template<class T, T N> constexpr T extent(int (&)[N], T value) { return value + N; }
template<class T, T N> constexpr T extent(T value, int (&)[N]) { return value * N; }
template<class T, T N> constexpr T slots(Board<N>, int (&)[N]) { return N; }
template<class T, T N> constexpr T slots(int (&)[N], Board<N>) { return N + 1; }

int main() {
    int values[4]{};
    static_assert(std::is_same_v<decltype(extent(values)), decltype(sizeof(0))>);
    static_assert(std::is_same_v<decltype(extent(values, 3)), int>);
    static_assert(std::is_same_v<decltype(extent(3, values)), int>);
    static_assert(std::is_same_v<decltype(slots(Board<4>{}, values)), unsigned>);
    static_assert(std::is_same_v<decltype(slots(values, Board<4>{})), unsigned>);
    return int(extent(values)) + extent(values, 3) + extent(5, values)
         + slots(Board<4>{}, values) + slots(values, Board<4>{});
}
