#include <array>
#include <tuple>
#include <utility>

constexpr int choose() {
    std::pair<int, int> a{2, 3}, b{1, 6};
    std::array<int, 2> goals{4, 5}, bonus{1, 2};
    std::swap(a, b);
    std::swap(goals, bonus);
    auto x = std::tuple_cat(a, goals);
    auto y = std::tuple_cat(b, bonus);
    if (!(a < b && goals < bonus && x < y)) return -1;
    std::swap(x, y);
    return std::apply([](int p, int q, int r, int s) { return p * q + r + s; }, x);
}
static_assert(choose() == 15);
int main() {
    return choose();
}
