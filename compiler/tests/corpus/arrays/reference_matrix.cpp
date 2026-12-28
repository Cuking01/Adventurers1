using Grid = int[2][3];
struct Table {
    const Grid& rows;
    constexpr Table(const Grid& in) : rows{in} {}
};
constexpr Grid costs{{1, 4, 2}, {9, 3, 8}};
constexpr Table table(costs);
static_assert(&table.rows == &costs && table.rows[1][1] == 3);

int calls = 0;
Grid weights{{1, 2, 3}, {4, 5, 6}};
Grid& touch() {
    ++calls;
    return weights;
}
int main() {
    const Table cached(touch());
    Grid& data{touch()};
    data[0][1] = 7;
    return table.rows[0][2] + cached.rows[0][1] + calls;
}
