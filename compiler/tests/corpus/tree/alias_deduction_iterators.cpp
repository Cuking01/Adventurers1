#include <map>
#include <set>
#include <type_traits>
#include <utility>

int main() {
    int keys[]{5, 2, 9};
    std::pair<int, int> entries[]{{4, 19}, {8, 21}};
    std::set numbers(keys, keys + 3);
    std::map scores(entries, entries + 2);
    std::set pairs(entries, entries + 2);
    static_assert(std::is_same_v<decltype(numbers), std::set<int>>);
    static_assert(std::is_same_v<decltype(scores), std::map<int, int>>);
    static_assert(std::is_same_v<decltype(pairs), std::set<std::pair<int, int>>>);
    if (pairs.begin()->first != 4) return -1;
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_containers_ranges)
    std::set copied(std::from_range, keys);
    std::map indexed(std::from_range, entries);
    std::set raw(std::from_range, entries);
    static_assert(std::is_same_v<decltype(copied), std::set<int>>);
    static_assert(std::is_same_v<decltype(indexed), std::map<int, int>>);
    static_assert(std::is_same_v<decltype(raw), std::set<std::pair<int, int>>>);
    if (*copied.begin() != 2 || indexed.at(8) != 21 || raw.begin()->first != 4) return -2;
#endif
    return *numbers.begin() + scores.at(4) + scores.at(8);
}
