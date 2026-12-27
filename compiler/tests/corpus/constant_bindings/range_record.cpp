struct Skill {
    int rank;
    int cost;
};
struct Skills {
    Skill items[3];
    int starts;
    int stops;
    constexpr Skill* begin() {
        ++starts;
        return items + 1;
    }
    constexpr Skill* end() {
        ++stops;
        return items + 3;
    }
};
constexpr Skills& select(Skills& entries, int& calls) {
    ++calls;
    return entries;
}
constexpr int run(int n) {
    Skills values{{{1, 7}, {2, 9}, {3, 11}}, 0, 0};
    int calls = 0;
    for (auto& [rank, cost] : select(values, calls))
        cost -= rank + n;
    return calls * 1000 + 100 * values.starts + 10 * values.stops + values.items[1].cost;
}
static_assert(run(2) == 1115);
int main() {
    return run(3);
}
