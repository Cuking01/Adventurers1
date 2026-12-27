struct Row {
    int values[2];
    constexpr int (&data())[2] { return values; }
};
constexpr int sum() {
    Row row{{2, 3}};
    int(&cells)[2] = row.data();
    cells[0] += 5;
    row.data()[1] *= 3;
    return 10 * row.values[0] + cells[1];
}
static_assert(sum() == 79);
int main() {
    return sum();
}
