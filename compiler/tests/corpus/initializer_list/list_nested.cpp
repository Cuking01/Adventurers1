#include <initializer_list>
using std::initializer_list;
struct Cell {
    int x, y;
};
template <class T> constexpr int total(initializer_list<initializer_list<T>> rows) {
    int result = 0;
    for (auto row : rows)
        for (auto v : row)
            result += v;
    return result;
}
template <class T> constexpr int mix(initializer_list<T> row) {
    return row.begin()[1].x * 10 + row.begin()[0].y;
}
template <class T, unsigned N> constexpr int arrayOf(T (&&row)[N]) {
    return row[0].y + row[1].x + static_cast<int>(N);
}
static_assert(total({{1, 2}, {}, {4}}) == 7);
static_assert(mix<Cell>({{1, 4}, {8, 3}}) == 84);
static_assert(arrayOf<Cell>({{1, 2}, {4, 5}}) == 8);
int main() {
    return total({{1, 3}, {2, 4, 6}}) + mix<Cell>({{3, 4}, {6, 2}}) + arrayOf<Cell>({{1, 5}, {6, 8}});
}
