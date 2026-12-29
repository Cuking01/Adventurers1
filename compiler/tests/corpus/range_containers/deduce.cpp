#include <ranges>
#include <deque>
#include <map>
#include <set>
#include <type_traits>
#include <unordered_map>
#include <vector>

int main() {
    int values[] = {1, 2, 3};
    std::pair<int, int> pairs[] = {{1, 19}, {2, 14}};
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_ranges_to_container)
    auto a = std::ranges::to<std::vector>(pairs);
    auto b = std::ranges::to<std::deque>(values);
    auto c = values | std::ranges::to<std::set>();
    auto d = a | std::ranges::to<std::map>();
    auto e = std::ranges::to<std::unordered_map>(d);
#else
    std::vector a(pairs, pairs + 2);
    std::deque b(values, values + 3);
    std::set c(values, values + 3);
    std::map d(a.begin(), a.end());
    std::unordered_map<int, int> e(d.begin(), d.end());
#endif
    static_assert(std::is_same_v<decltype(a), std::vector<std::pair<int, int>>>);
    static_assert(std::is_same_v<decltype(e), std::unordered_map<int, int>>);
    return a[1].first + b[0] + *c.begin() + d.at(1) + e.at(1);
}
