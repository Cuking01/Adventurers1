#include <algorithm>
#include <array>
#include <ranges>
#include <type_traits>

int main() {
    using Team = std::array<int, 3>;
    const Team scores{4, 8, 5};
#if REJECT_CASE == 1
    return *std::ranges::find(Team{4, 8, 5}, 8);
#elif REJECT_CASE == 2
    return *std::ranges::begin(Team{4, 8, 5});
#elif REJECT_CASE == 3
    return *std::ranges::max_element(Team{4, 8, 5});
#elif REJECT_CASE == 4
    *std::ranges::find(scores, 8) = 1;
    return 0;
#else
    auto highest = std::ranges::max_element(scores);
    static_assert(std::is_same_v<decltype(highest), Team::const_iterator>);
    int calls = 0;
    auto lost = std::ranges::find_if(Team{1, 2, 3}, [&](int x) {
        ++calls;
        return x > 3;
    });
    static_assert(std::is_same_v<decltype(lost), std::ranges::dangling>);
    return 10 * calls + *highest;
#endif
}
