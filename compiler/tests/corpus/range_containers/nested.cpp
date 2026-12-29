#include <ranges>
#include <utility>
#include <vector>

struct Sum {
    int value = 0;
    void push_back(int n) { value += n; }
};

int main() {
    int groups[2][3] = {{1, 2, 3}, {4, 5, 6}};
    using Grid = std::vector<std::vector<int>>;
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_ranges_to_container)
    Grid result = std::ranges::to<Grid>(groups);
    auto total = result[1] | std::ranges::to<Sum>();
    auto saved = result[0].data();
    auto row = std::ranges::to<std::vector<int>>(std::move(result[0]));
#else
    Grid result;
    for (const auto& group : groups) result.emplace_back(group, group + 3);
    Sum total;
    for (int n : result[1]) total.push_back(n);
    auto saved = result[0].data();
    auto row = std::move(result[0]);
#endif
    if (saved != row.data() || row.size() != 3 || row[2] != 3) return -1;
    if (total.value != 15 || result[1].size() != 3) return -2;
    return row[2] + total.value + 24;
}
