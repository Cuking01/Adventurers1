#include <array>
#include <ranges>
#include <span>
#include <type_traits>

int main() {
    using Team = std::array<int, 2>;
#if REJECT_CASE == 1
    return *std::ranges::rbegin(Team{3, 4});
#elif REJECT_CASE == 2
    return *std::ranges::cbegin(Team{3, 4});
#elif REJECT_CASE == 3
    return *std::ranges::cdata(Team{3, 4});
#elif REJECT_CASE == 4
    return *std::ranges::crbegin(Team{3, 4});
#elif REJECT_CASE == 5
    return *std::ranges::data(Team{3, 4});
#elif REJECT_CASE == 6
    Team values{3, 4};
    *std::ranges::crbegin(values) = 9;
    return 0;
#else
    Team values{3, 4};
    auto pos = std::ranges::rbegin(std::span<int>{values});
    *pos = 7;
    auto back = std::ranges::crbegin(values);
    static_assert(std::is_same_v<decltype(*back), const int&>);
    return 10 * values[1] + *back;
#endif
}
