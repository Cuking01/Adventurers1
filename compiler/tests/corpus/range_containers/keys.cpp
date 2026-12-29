#include <functional>
#include <map>
#include <ranges>
#include <set>
#include <unordered_map>
#include <unordered_set>

int main() {
    int values[] = {4, 2, 3, 2, 1};
    int extra[] = {1, 5};
    using Ranked = std::set<int, std::greater<int>>;
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_ranges_to_container)
    auto ordered = std::ranges::to<Ranked>(values, std::greater<int>{});
#else
    Ranked ordered(values, values + 5);
#endif
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_containers_ranges)
    std::unordered_set<int> hashed(std::from_range, ordered);
    ordered.insert_range(extra);
    hashed.insert_range(extra);
#else
    std::unordered_set<int> hashed(ordered.begin(), ordered.end());
    ordered.insert(extra, extra + 2);
    hashed.insert(extra, extra + 2);
#endif
    if (ordered.size() != 5 || *ordered.begin() != 5 || !hashed.contains(5)) return -1;
    auto pairs = ordered | std::views::transform([](int x) { return std::pair<int, int>{x, x * 10}; });
    std::pair<int, int> update[] = {{6, 12}, {3, 99}};
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_containers_ranges)
    std::map<int, int> m(std::from_range, pairs);
    std::unordered_map<int, int> table(std::from_range, m, 13);
    m.insert_range(update);
    table.insert_range(update);
#else
    std::map<int, int> m;
    for (auto item : pairs) m.insert(item);
    std::unordered_map<int, int> table(m.begin(), m.end(), 13);
    m.insert(update, update + 2);
    table.insert(update, update + 2);
#endif
    if (m.size() != 6 || table.size() != 6 || table.at(6) != 12 || m.at(3) != 30) return -2;
    return table.at(3) + m.at(6);
}
