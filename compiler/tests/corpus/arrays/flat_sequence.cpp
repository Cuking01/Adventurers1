int serial;
int next() {
    return ++serial;
}
int initial[][2] = {next(), next(), next()};

int main() {
    using Row = int[2];
    Row rows[] = {next(), next(), {next()}, next()};
    static_assert(sizeof(rows) / sizeof(rows[0]) == 3);
    decltype(rows) more = {1, 2, 3};
    static_assert(sizeof(more) == sizeof(rows));
    if (more[1][0] != 3 || more[2][1]) return -1;
    if (serial != 7 || initial[1][0] != 3 || initial[1][1] || rows[1][1] || rows[2][1]) return -1;
    return initial[0][0] * 1000 + rows[0][1] * 100 + rows[1][0] * 10 + rows[2][0];
}
