constexpr int costs[][3] = {{1, 2, 3}, {5, 7}, {11}};
constexpr int width = sizeof(costs[0]) / sizeof(costs[0][0]);
constexpr int height = sizeof(costs) / sizeof(costs[0]);

constexpr int total() {
    int copy[height][width] = {};
    int sum = 0;
    for (int i = 0; i < height; ++i) {
        for (int j = 0; j < width; ++j) {
            copy[i][j] = costs[i][j];
            sum += copy[i][j];
        }
    }
    return sum;
}

static_assert(width == 3 && height == 3);
static_assert(costs[1][1] == 7 && costs[2][2] == 0);
static_assert(total() == 29);

int main() {
    return total() + costs[2][0];
}
