struct Point {
    int x, y;
    constexpr int total() const { return x + y; }
};

constexpr Point start(int n) {
    return {n, n + 1};
}
constexpr Point advance(Point point, int distance) {
    point.x += distance;
    point.y += point.x;
    return point;
}

constexpr auto origin = start(2);
constexpr Point next = advance(origin, 3);
static_assert(origin.total() == 5 && next.x == 5 && next.y == 8);
static_assert(advance(start(2), 3).total() == 13);
int main() {
    return advance(origin, 4).total() + next.total();
}
