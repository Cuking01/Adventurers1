#include <deque>
#include <ranges>
#include <vector>

int main() {
    int data[] = {1, 2, 3, 4, 5, 6};
    auto even = data | std::views::filter([](int x) { return x % 2 == 0; });
    auto scale = std::views::transform([](int n) { return n * 3; });
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_ranges_to_container)
    auto collect = scale | std::ranges::to<std::vector<int>>();
    auto v = even | collect;
#else
    std::vector<int> v;
    for (int x : even | scale) v.push_back(x);
#endif
    if (v.size() != 3 || v[0] != 6 || v[2] != 18) return -1;
    std::deque<int> q;
    int more[] = {10, 11};
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_containers_ranges)
    q.assign_range(v);
    auto p = q.insert_range(q.cbegin() + 1, more);
    if (*p != 10 || q[3] != 12) return -2;
    q.append_range(even);
    v.assign_range(q | std::views::drop(3));
#else
    q.assign(v.begin(), v.end());
    auto p = q.insert(q.cbegin() + 1, more, more + 2);
    if (*p != 10 || q[3] != 12) return -2;
    for (int x : even) q.push_back(x);
    v.assign(q.begin() + 3, q.end());
#endif
    if (v.size() != 5 || v[0] != 12 || v.back() != 6) return -3;
    int result = 0;
    for (int n : v) result += n;
    return result;
}
