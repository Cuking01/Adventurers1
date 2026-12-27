#include <tuple>
#include <type_traits>

using Stats = std::tuple<int, double, int&, bool>;
static_assert(std::tuple_size<Stats>::value == 4);
static_assert(std::tuple_size_v<const Stats> == 4);
static_assert(std::is_same_v<typename std::tuple_element<1, Stats>::type, double>);
static_assert(std::is_same_v<std::tuple_element_t<1, const Stats>, const double>);
static_assert(std::is_same_v<std::tuple_element_t<2, const Stats>, int&>);

int main() {
    int damage = 7;
    const Stats stats{12, 1.5, damage, true};
    std::get<2>(stats) += 2;
    return damage + int(std::get<double>(stats) * std::get<0>(stats));
}
