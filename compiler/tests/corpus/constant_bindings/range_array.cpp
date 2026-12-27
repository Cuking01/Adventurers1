constexpr int run(int n) {
    int values[][2] = {{1, 2}, {3, 4}, {5, 6}};
    for (auto& [a, b] : values) {
        if (a == 3) continue;
        b += n;
    }
    int sum = 0;
    for (auto [x, y] : values) {
        if (x == 5) break;
        x += y;
        sum += x;
    }
    return sum * 100 + values[2][1] * 10 + values[0][0];
}
static_assert(run(1) == 1171);
int main() {
    return run(2);
}
