#include <array>
#include <tuple>
#include <utility>

int cost(int n, int weight) { return n * weight; }
int& larger(int& a, int& b) { return a > b ? a : b; }

int main() {
    std::pair p{3, 7};
    std::apply(larger, p) += 2;
    int sum = std::apply(cost, p);
    std::array bonus{1, 2, 4};
    std::apply([&](int x, int y, int z) { sum += x + y + z; }, bonus);
    auto stats = std::make_tuple(4, 3);
    return sum + std::apply(&cost, stats);
}
