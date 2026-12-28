union Amount {
    int base;
    int range[3];
    int cost = 7;
    constexpr int sum() const { return range[0] + range[2]; }
};
union Score {
    int id;
    double weight;
    constexpr Score() : id(8) {}
    constexpr Score(int n) : id(n) {}
    constexpr Score(double d) : weight(d) {}
};
constexpr Amount a{};
constexpr Amount b{12};
constexpr Score values[]{Score(), Score{4.25}, Score{3}};
constexpr Score pick(int n) {
    return values[n];
}
static_assert(a.cost == 7 && b.base == 12);
static_assert(pick(1).weight == 4.25 && pick(2).id == 3);
static_assert(sizeof(a.range) == sizeof(int[3]));
int main() {
    return values[0].id * 10 + int(pick(1).weight * 4) + a.cost + b.base;
}
