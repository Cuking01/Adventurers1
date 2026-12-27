#include <type_traits>
#include <utility>
template <class T> int info(T& value) {
    if constexpr (std::is_same_v<decltype(value), int&>)
        return 17;
    else
        return 42;
}
int main() {
    auto t = std::make_pair(7, 3.5);
    static_assert(std::is_same_v<decltype(t), std::pair<int, double>>);
    static_assert(std::is_same_v<decltype((t.first)), int&>);
    static_assert(std::is_same<decltype(t.second), double>::value);
    typename std::remove_reference<decltype((t.first))>::type z = 7;
    std::remove_cv_t<decltype(t.second)> y = 14.25;
    return info(t.first) + info(t.second) + int(y) + z;
}
