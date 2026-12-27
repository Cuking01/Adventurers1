struct Pattern {
    int costs[3];
    int scale;
};
constexpr int run(int n) {
    Pattern combo{{2, 3, n}, 2};
    auto [items, factor] = combo;
    auto& [first, middle, last] = items;
    middle += first;
    last *= factor;
    return combo.costs[1] * 100 + items[1] * 10 + items[2];
}
static_assert(run(4) == 358);
int main() {
    return run(3);
}
