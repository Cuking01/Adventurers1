#include <type_traits>

struct Score {
    int n;
    constexpr Score(int points) : n(points * 2) {}
};
template<Score S> struct Rule { static constexpr int value() { return S.n; } };
template<Score S> constexpr int score() { return S.n; }
template<class T, T V> struct Typed { static constexpr int points() { return V.n; } };
using A = Rule<Score{8}>;
using B = Rule<8>;
static_assert(std::is_same_v<A, B>);
static_assert(score<5>() == 10);
static_assert(Typed<Score, 7>::points() == 14);
int main() { return A::value() + score<6>() + Typed<Score, 7>::points(); }
