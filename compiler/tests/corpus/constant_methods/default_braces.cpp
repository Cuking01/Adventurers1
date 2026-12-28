#include <initializer_list>
struct Weights {
    int base = 4, boost = 1;
};
struct Limit {
    int value;
    constexpr Limit(int x) : value(x) {}
};

template <class T = Weights> constexpr int pick(T weights = {}) {
    return weights.base + weights.boost;
}
constexpr int sum(const int (&pair)[2] = {2, 5}) {
    return pair[0] + pair[1];
}
constexpr int read(const Weights& value = {6, 7}) {
    return value.base + value.boost;
}
constexpr int cost(Limit n = {8}) {
    return n.value;
}
constexpr int count(std::initializer_list<int> values = {3, 5}) {
    return *values.begin() + values.size();
}
constexpr int fixed(int x = {}) {
    return x + 3;
}

static_assert(pick() == 5 && sum() == 7 && read() == 13);
static_assert(cost() == 8 && count() == 5 && fixed() == 3);
int main() {
    return pick() + sum() + read() + cost() + count() + fixed();
}
