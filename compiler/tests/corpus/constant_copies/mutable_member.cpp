struct Cache {
    mutable int hit;
    int cost;
    constexpr Cache(int n) : hit(0), cost(n) {}
    constexpr Cache(const Cache& other) : hit(0), cost(other.cost) {}
    constexpr int score() const { return cost + hit++; }
};
struct Item : Cache {
    int id;
};
constexpr Item a{{5}, 2};
constexpr Item b = a;
constexpr int* hit = &a.hit;
static_assert(b.id == 2 && b.cost == 5 && &b.hit != hit);
constexpr int test() {
    const Cache local{4};
    int n = local.score();
    Cache copy = local;
    return n + local.score() + copy.score();
}
static_assert(test() == 13);

int main() {
    *hit = 3;
    int n = a.score();
    return n + b.score() + a.hit + b.hit;
}
