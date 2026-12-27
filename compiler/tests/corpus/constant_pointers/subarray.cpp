constexpr int run() {
    int rows[2][3] = {{1, 3, 5}, {2, 4, 6}};
    int(*p)[3] = rows;
    int* cell = *(p + 1);
    cell[1] += (*p)[2];
    return p[1][1] * 10 + rows[1][0];
}
static_assert(run() == 92);
int main() {
    return run();
}
