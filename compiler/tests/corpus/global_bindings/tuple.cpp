#include <array>
#include <tuple>
#include <type_traits>

int shared = 6;
std::tuple<int, int&, int> initial{3, shared, 8};
auto [left, center, right] = initial;
auto& [one, two, three] = initial;
std::array<int, 2> row{7, 9};
auto [x, y] = row;
const auto& [bottom, top] = row;
static_assert(std::is_same_v<decltype(center), int&>);
static_assert(std::is_same_v<decltype(one), int>);
static_assert(std::is_same_v<decltype(bottom), const int>);
int main() {
    one = 5;
    center = 4;
    three = 9;
    row[0] += 6;
    if (&center != &two || &shared != &two || &bottom != &row[0]) return -1;
    return left + shared * 10 + right * 100 + one + three + x + y + bottom + top;
}
