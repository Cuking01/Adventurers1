struct Point {
    int x, y;
};

constexpr int weighted_sum() {
    int items[] = {5, 2, 1};
    int sum = 0;
    for (int i = 1; int item : items) sum += i++ * item;
    return sum;
}
static_assert(weighted_sum() == 12);

int main() {
    Point points[] = {{1, 2}, {3, 4}, {5, 6}};
    int sum = 0;
    for (int i = 0; auto& [x, y] : points) {
        x += ++i;
        if (i == 2) continue;
        sum += x * y;
    }
    for (++sum; auto& point : points) sum += point.x;
    return sum + weighted_sum();
}
