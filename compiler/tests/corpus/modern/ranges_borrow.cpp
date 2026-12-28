#include <algorithm>
#include <array>
#include <ranges>
#include <span>
#include <string_view>
#include <type_traits>

int main() {
    using Owner = std::array<int, 3>;
    using View = std::span<int>;
    static_assert(std::is_same_v<std::ranges::borrowed_iterator_t<Owner>, std::ranges::dangling>);
    static_assert(std::is_same_v<std::ranges::borrowed_iterator_t<Owner&>, Owner::iterator>);
    static_assert(std::is_same_v<std::ranges::borrowed_iterator_t<View>, View::iterator>);
    auto lost = std::ranges::find(Owner{2, 1, 3}, 2);
    auto least = std::ranges::min_element(Owner{2, 1, 3});
    static_assert(std::is_same_v<decltype(lost), std::ranges::dangling>);
    static_assert(std::is_same_v<decltype(least), std::ranges::dangling>);
    int values[] = {3, 2, 7};
    auto high = std::ranges::max_element(View{values});
    *high = 9;
    auto word = std::ranges::find(std::string_view{"world"}, 'r');
    int n = std::ranges::count(Owner{3, 1, 3}, 3);
    auto begin = std::ranges::begin(View{values});
    auto end = std::ranges::end(View{values});
    return 1000 * values[2] + 100 * n + 10 * (end - begin) + (*word == 'r' ? 1 : 0);
}
