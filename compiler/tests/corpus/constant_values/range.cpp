struct Row {
    int low, high;
};
constexpr Row items[] = {{1, 3}, {4, 7}, {9, 14}};

constexpr int total() {
    int sum = 0;
    for (auto row : items) {
        row.high -= row.low;
        sum += row.high;
    }
    for (const auto& row : items)
        sum += row.low;
    return sum;
}
static_assert(total() == 24 && items[2].high == 14);
int main() {
    return total() + items[1].high;
}
