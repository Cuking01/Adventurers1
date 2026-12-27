#include <array>

using Row = std::array<int, 3>;
using Grid = std::array<Row, 2>;

constexpr Row attack{3, 4, 8};
constexpr Row defend{5, 7, 9};
constexpr Grid grid{{attack, defend}};

constexpr int& cell(Grid& values, int row, int col) {
    return values[row][col];
}
constexpr int edit(Grid values) {
    int r = 0, c = 0;
    cell(values, r++, c++) *= 3;
    values[r][c] += values[0][0];
    return values[1][1] + values[0].back();
}
static_assert(grid[1][2] == 9 && edit(grid) == 24);
int main() {
    return edit(grid) - grid[0][1];
}
