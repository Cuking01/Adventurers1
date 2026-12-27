#include <array>
#include <tuple>
constexpr int check() {
    std::pair<int, int> prices{3, 4};
    std::array<int, 2> times{5, 6};
    auto combined = std::tuple_cat(prices, times, std::make_tuple(7));
    return std::get<0>(combined) + std::get<2>(combined) + std::get<4>(combined);
}
static_assert(check() == 15);
int main() {
    return check();
}
