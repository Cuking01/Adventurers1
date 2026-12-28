int points[][2] = {1, 2, 3};
template <class T> constexpr int rows() {
    T a[] = {1, 2, 3};
    return sizeof(a) / sizeof(a[0]);
}
static_assert(rows<int>() == 3 && rows<int[2]>() == 2);

constexpr int weights[][2][2] = {1, 2, {3}, 4, 5, 6, 7, {{8}, 9}};
static_assert(sizeof(weights) / sizeof(weights[0]) == 3);
static_assert(weights[0][1][1] == 0 && weights[1][1][0] == 6 && weights[2][1][0] == 9);

constexpr int score(int seed) {
    int rows[][2] = {{seed}, 2, 3, {}, 4};
    return int(sizeof(rows) / sizeof(rows[0])) * 100 + rows[0][0] + rows[0][1] + rows[1][1] + rows[2][0] +
           rows[3][0] + rows[3][1];
}
static_assert(score(6) == 413);

int main() {
    int table[128][32] = {3, 5};
    return score(points[1][0]) + points[1][1] + weights[1][0][0] + table[0][1] + table[127][31];
}
