namespace game {
struct Sentinel {
    int* last;
};
struct Iterator {
    int* cursor;
    int* visits;
    constexpr int& operator*() const { return *cursor; }
    constexpr Iterator& operator++() {
        ++*visits;
        ++cursor;
        return *this;
    }
};
constexpr bool operator!=(const Iterator& it, Sentinel end) {
    return it.cursor != end.last;
}
struct Queue {
    int a[4];
    int advances;
};
constexpr Iterator begin(Queue& q) {
    return {q.a, &q.advances};
}
constexpr Sentinel end(Queue& q) {
    return {q.a + 4};
}
} // namespace game
constexpr int test(int low) {
    game::Queue q{{1, 2, 3, 4}, 0};
    int result = 0;
    for (auto& x : q) {
        if (x < low) continue;
        if (x == 4) break;
        x += 5;
        result = result * 10 + x;
    }
    return result * 100 + q.advances * 10 + q.a[1];
}
static_assert(test(2) == 7837);
int main() {
    return test(3);
}
