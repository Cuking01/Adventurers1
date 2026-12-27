#include <array>
constexpr auto fixed = std::to_array<int>({3, 6, 7});
static_assert(fixed.size() == 3 && fixed[2] == 7);
constexpr auto names = std::to_array({"ice", "rain"});
static_assert(names[0][2] == 'e');
constexpr int ticket(int n) {
    auto values = std::to_array({++n, ++n, ++n});
    if (n != values[2]) return -1;
    return values[0] * 100 + values[1] * 10 + values[2];
}
static_assert(ticket(0) == 123);
struct Cell {
    int price, count;
};
int main() {
    auto slots = std::to_array<Cell>({{3, 1}, {6, 2}});
    auto values = std::to_array<double>({3, 6.5, 7});
    return names[1][0] - 'a' + ticket(3) + fixed[0] + slots[1].price * slots[1].count +
           static_cast<int>(values[1]);
}
