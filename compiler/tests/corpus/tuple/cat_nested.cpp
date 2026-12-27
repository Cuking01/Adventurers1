#include <array>
#include <tuple>
#include <type_traits>

int main() {
    std::array<std::tuple<int>, 1> left{std::tuple{5}};
    auto nested = std::tuple_cat(left);
    static_assert(std::is_same_v<decltype(nested), std::tuple<std::tuple<int>>>);
    auto pair = std::make_tuple(std::pair{3, 4});
    auto result = std::tuple_cat(nested, pair);
    static_assert(std::is_same_v<decltype(result), std::tuple<std::tuple<int>, std::pair<int, int>>>);
    std::get<0>(std::get<0>(nested)) += 1;
    return std::get<0>(std::get<0>(result)) * 10 + std::get<1>(result).second;
}
