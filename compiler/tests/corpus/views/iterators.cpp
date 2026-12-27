#include <array>
#include <initializer_list>
#include <iterator>
#include <numeric>
#include <span>

int main() {
    int raw[] = {2, 3, 5, 7};
    std::span<int> all(std::data(raw), std::size(raw));
    const auto middle = all.subspan(1, 2);
    *std::begin(middle) += 1;
    auto pos = std::end(all);
    std::advance(pos, -2);
    if (std::next(pos, 2) != std::end(all)) return -1;

    std::initializer_list<int> extra = {11, 13};
    std::span<const int> bonus(std::data(extra), std::size(extra));
    int sum = std::accumulate(std::cbegin(bonus), std::cend(bonus), 0);
    const std::array<int, 2> limits{4, 8};
    if (*std::data(limits) != *std::prev(pos)) return -2;
    std::array<const int, 2> fixed{3, 4};
    std::span<const int> table(std::data(fixed), std::size(fixed));
    if (table.back() != *std::cbegin(limits)) return -3;
    return sum + *std::next(pos) + std::ssize(limits) + *std::cbegin(raw);
}
