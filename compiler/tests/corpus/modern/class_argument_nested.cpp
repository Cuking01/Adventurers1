#include <type_traits>
struct Base { int value; };
struct Rule : Base {
    int costs[2];
    unsigned high : 5;
    unsigned low : 3;
};
constexpr Rule rule{{12}, {5, 6}, 13, 2};
template<Rule R = rule> struct Evaluate {
    static constexpr int value() { return R.value + R.costs[0] + R.costs[1] + R.high - R.low; }
};
static_assert(std::is_same_v<Evaluate<>, Evaluate<Rule{{12}, {5, 6}, 13, 2}>>);
static_assert(!std::is_same_v<Evaluate<>, Evaluate<Rule{{12}, {6, 5}, 13, 2}>>);
static_assert(Evaluate<>::value() == 34);

template<class T, T key> struct Holder { static constexpr int index() { return key.costs[1]; } };
template<class T> struct Match {};
template<Rule R> struct Match<Evaluate<R>> {
    static constexpr int score() { return R.low; }
};
int main() { return Evaluate<>::value() + Holder<Rule, rule>::index() + Match<Evaluate<>>::score(); }
