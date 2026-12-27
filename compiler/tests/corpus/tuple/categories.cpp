#include <tuple>
#include <type_traits>
#include <utility>

int main() {
    std::tuple values{3, 4.5, false};
    static_assert(std::tuple_size_v<decltype(values)> == 3);
    static_assert(std::is_same_v<decltype(std::get<0>(values)), int&>);
    static_assert(std::is_same_v<decltype(std::get<int>(std::move(values))), int&&>);
    const auto saved = values;
    static_assert(std::is_same_v<decltype(std::get<1>(saved)), const double&>);
    static_assert(std::is_same_v<decltype(std::get<0>(std::move(saved))), const int&&>);
    std::get<double>(values) *= 2;
    std::get<bool>(values) = true;
    return int(std::get<1>(values) + std::get<1>(saved)) + std::get<2>(values);
}
