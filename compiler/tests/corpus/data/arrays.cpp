int dot(const int* a, const int* b, int n) {
    int sum = 0;
    for (int i = 0; i < n; ++i) sum += a[i] * b[i];
    return sum;
}

int main() {
    int grid[2][4] = {{1, 2, -3, 4}, {7, 6, 5, 8}};
    grid[1][3] -= grid[0][2];
    int* p = grid[1] + 4;
    return dot(grid[0], grid[1], p - grid[1]) * 100 - *(p - 1);
}
