#include <array>
#include <ranges>
#include <utility>
#include <vector>

int main() {
    using Line = std::array<int, 2>;
    using Grid = std::vector<std::vector<int>>;
    std::vector<Line> rows;
    rows.push_back(Line{1, 2});
    rows.push_back(Line{3, 4});
    auto source = std::views::all(std::move(rows));
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_ranges_to_container)
    auto grid = std::ranges::to<Grid>(source);
    auto frozen = std::ranges::to<Grid>(std::as_const(source));
    auto again = std::ranges::to<Grid>(std::move(source));
#else
    Grid grid;
    for (auto& row : source) grid.emplace_back(row.begin(), row.end());
    Grid frozen;
    for (const auto& row : std::as_const(source)) frozen.emplace_back(row.begin(), row.end());
    Grid again;
    for (auto& row : source) again.emplace_back(row.begin(), row.end());
#endif
    if (grid.size() != 2 || again.size() != 2) return -1;
    if (grid[0].size() != 2 || again[1].size() != 2) return -2;
    if (grid[0][1] != 2 || grid[1][0] != 3) return -3;
    if (frozen.size() != 2 || frozen[1].size() != 2 || frozen[1][1] != 4) return -4;
    return again[1][1] * 10 + grid[0][1];
}
