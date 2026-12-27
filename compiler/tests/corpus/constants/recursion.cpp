constexpr int choose(int n, int k) {
    return k == 0 || n == k ? 1 : choose(n - 1, k - 1) + choose(n - 1, k);
}

constexpr int width = choose(4, 2);
static_assert(width == 6);
static_assert(choose(9, 4) == 126);

int main() {
    int row[width] = {};
    row[width - 1] = choose(8, 3);
    return row[5] + choose(7, 2);
}
