struct Item {
    int rank;
};

constexpr int score(const Item& item) {
    return item.rank + 10;
}
constexpr int score(Item&& item) {
    return item.rank + 20;
}
constexpr Item fresh(int n) {
    return Item{n};
}
constexpr Item anchor{5};
static_assert(score(anchor) == 15);
static_assert(score(fresh(2)) == 22 && score(Item{3}) == 23);
int main() {
    return score(anchor) * 100 + score(fresh(5));
}
