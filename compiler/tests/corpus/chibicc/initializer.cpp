// Adapted from test/initializer.c in rui314/chibicc (MIT, see LICENSE here).
// https://github.com/rui314/chibicc/blob/90d1f7f199cc55b13c7fdb5839d1409806633fdb/test/initializer.c
// Use scoped C++ aggregates, preserving the nested and omitted initializer tests.
struct Pair { int x, y; };
struct Grid { int values[2][3]; Pair pair; };
int main() {
    int row[3] = {1, 2, 3};
    if (row[0] != 1 || row[1] != 2 || row[2] != 3) return __LINE__;
    int matrix[2][3] = {{1, 2, 3}, {4, 5, 6}};
    if (matrix[0][1] != 2 || matrix[1][0] != 4 || matrix[1][2] != 6) return __LINE__;
    int empty[3] = {};
    if (empty[0] || empty[1] || empty[2]) return __LINE__;
    Grid part = {{{1, 2}, {4}}, {7}};
    if (part.values[0][2] || part.values[1][1] || part.values[1][2]) return __LINE__;
    if (part.pair.x != 7 || part.pair.y) return __LINE__;
    Pair pairs[] = {{1, 2}, {3, 4}, {5}};
    if (pairs[1].y != 4 || pairs[2].x != 5 || pairs[2].y) return __LINE__;
    return 0;
}
