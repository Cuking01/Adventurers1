struct Stock {
    int count;
    static constexpr int take(Stock* ptr);
    constexpr int take();
};
constexpr int (*fromTable)(Stock*) = &Stock::take;
constexpr int (Stock::*fromSelf)() = &Stock::take;
constexpr int Stock::take() {
    return --count;
}
constexpr int Stock::take(Stock* p) {
    return p->count + 1;
}
constexpr int run() {
    Stock pool{4};
    int before = fromTable(&pool);
    int after = (pool.*fromSelf)();
    return 10 * before + after;
}
static_assert(run() == 53);
int main() {
    return run();
}
