using Row = int[3];
struct Pair {
    Row& data;
    const Row& view;
    constexpr Pair(Row& a) : data(a), view{a} {}
};
struct Index {
    Row& data;
};
constexpr int update(Row& row, int n) {
    row[0] += n;
    return row[0];
}
constexpr int read(const Row& row) {
    return row[1] + row[2];
}
constexpr int run(int n) {
    Row row{1, 3, 5};
    Pair p(row);
    Index ref{{row}};
    Row& local{row};
    local[1] += n;
    int total = update({row}, n);
    p.data[2] += total;
    if (&p.view != &ref.data || &local != &row) return -1;
    return read({p.view}) + read({1, 3, 7}) + ref.data[0];
}
static_assert(run(2) == 26);
int main() {
    return run(5);
}
