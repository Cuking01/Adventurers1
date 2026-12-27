struct Item {
    int value;
    constexpr operator int() const { return value + 1; }
};
constexpr int pick(bool ready, Item first, Item second) {
    return ready ? first : second;
}
constexpr int sum() {
    Item levels[] = {{1}, {3}, {5}};
    int total = 0;
    for (int level : levels)
        total += level;
    return total;
}
static_assert(pick(false, Item{2}, Item{4}) == 5);
static_assert(sum() == 12);
int main() {
    return pick(true, Item{1}, Item{3}) * sum();
}
