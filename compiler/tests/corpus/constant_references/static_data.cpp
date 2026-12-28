#include <type_traits>

struct Move {
    int cost;
    int power;
};
constexpr Move moves[] = {{2, 7}, {3, 8}, {5, 11}};
constexpr auto& all = moves;
constexpr const Move& selected = all[1];
constexpr const Move& alias = selected;
constexpr auto& power = alias.power;
constexpr auto after = &selected + 1;
struct Policy {
    static constexpr const Move& fallback = all[0];
};
static_assert(std::is_same_v<decltype(all), const Move (&)[3]>);
static_assert(&alias == &moves[1] && &power == &selected.power);
static_assert(after == &moves[2] && after->cost == 5);
static_assert(power + Policy::fallback.power == 15);

int state = 5;
constexpr int& points = state;
constexpr auto& same = points;
static_assert(&same == &state);
int main() {
    points += after->power;
    same += selected.power;
    return state + power + Policy::fallback.cost;
}
