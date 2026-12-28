#include <initializer_list>

using Row = std::initializer_list<int>;
struct Score {
    int (*adjust)(int);
    int initial;
    Row values;
};
constexpr int twice(int x) {
    return x * 2;
}

constexpr Score base{.adjust = twice, .initial = 4, .values = {1, 7}};
constinit Score records[] = {{twice, 3, {5, 9}}, base};
static_assert(base.adjust(base.values.begin()[1]) == 14);
int add(Score& score) {
    for (int n : score.values)
        score.initial += score.adjust(n);
    return score.initial;
}
int tick() {
    static constinit Score previous{.adjust = twice, .initial = 10, .values = {2, 3}};
    return add(previous);
}
int main() {
    if (records[1].values.begin() != base.values.begin()) return -1;
    int n = tick();
    return add(records[0]) * 10000 + add(records[1]) * 100 + n + tick();
}
