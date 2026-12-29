#include <map>
#include <set>
#include <type_traits>
#include <utility>

int main() {
    std::set numbers{9, 5, 2};
    std::map scores{std::pair{4, 19}, std::pair{8, 21}};
    std::set pairs{std::pair{4, 19}, std::pair{8, 21}};
    std::map fixed{std::pair<const int, int>{4, 19}, std::pair<const int, int>{8, 21}};
    static_assert(std::is_same_v<decltype(numbers), std::set<int>>);
    static_assert(std::is_same_v<decltype(scores), std::map<int, int>>);
    static_assert(std::is_same_v<decltype(pairs), std::set<std::pair<int, int>>>);
    static_assert(std::is_same_v<decltype(fixed), std::map<int, int>>);
    if (pairs.begin()->first != 4 || fixed.at(8) != 21) return -1;
    return *numbers.begin() + scores.at(4) + scores.at(8);
}
