#include <tuple>

constexpr auto values = std::make_tuple(3, 5, 12);
static_assert(std::get<0>(values) + std::get<1>(values) == 8);

int main() {
    constexpr std::tuple<int, int> scale(2, 4);
    static_assert(std::get<0>(scale) * std::get<1>(scale) == 8);
    return std::get<2>(values) * std::get<1>(scale);
}
