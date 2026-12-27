#include <array>
#include <tuple>
#include <type_traits>

int main() {
    int health = 9, mana = 6;
    const int bonus = 1;
    const std::pair<int&, bool> pool{health, true};
    std::array<int, 1> scale{2};
    const auto views = std::tuple_cat(pool, std::tie(mana, bonus), scale);
    static_assert(std::is_same_v<decltype(views), const std::tuple<int&, bool, int&, const int&, int>>);
    std::get<0>(views) -= std::get<4>(views);
    std::get<2>(views) += std::get<3>(views);
    return health * 10 + mana;
}
