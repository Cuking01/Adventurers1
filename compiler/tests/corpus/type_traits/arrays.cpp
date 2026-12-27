#include <type_traits>
using Grid = const int[2][3][4];
using Rows = const int[][3];
static_assert(std::rank_v<int> == 0 && std::rank_v<Grid&> == 0);
static_assert(std::rank_v<Grid> == 3);
static_assert(std::extent_v<Grid> == 2 && std::extent_v<Grid, 1> == 3 && std::extent_v<Grid, 2> == 4);
static_assert(std::extent_v<Grid, 3> == 0 && std::extent_v<Grid, 500> == 0);
static_assert(std::is_array_v<Rows>);
static_assert(std::rank_v<Rows> == 2);
static_assert(std::extent_v<Rows> == 0 && std::extent_v<Rows, 1> == 3);
static_assert(std::is_same_v<std::remove_extent_t<Rows>, const int[3]>);
static_assert(std::is_same_v<std::remove_all_extents_t<Rows>, const int>);
static_assert(std::is_same_v<std::remove_all_extents_t<Grid>, const int>);
static_assert(std::is_same_v<std::remove_all_extents_t<Grid&>, Grid&>);
static_assert(std::is_same_v<std::decay_t<Rows>, const int (*)[3]>);

template <class T> constexpr int cells(const T& grid) {
    return std::extent_v<T> * std::extent_v<T, 1> + grid[0][1];
}
int main() {
    int grid[4][3] = {{1, 5, 7}};
    return cells(grid);
}
