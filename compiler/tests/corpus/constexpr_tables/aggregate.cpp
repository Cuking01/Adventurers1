struct Cost {
    int base;
    int rank[3];
    int cap = base * 4;
};

constexpr Cost costs[] = {{5, {1, 3, 7}}, {8, {2, 6}, 20}};
constexpr int sum() {
    Cost scratch{2, {3, 4}};
    for (const auto& cost : costs) {
        scratch.base += cost.cap;
        scratch.rank[2] += cost.rank[1];
    }
    return scratch.base + scratch.rank[2] + scratch.cap;
}

static_assert(costs[1].rank[2] == 0 && sum() == 59);
int main() {
    return sum() + costs[0].rank[2];
}
