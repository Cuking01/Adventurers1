#include <utility>

struct Score {
    int points;
    constexpr Score(int n) : points(n) {}
    template <class T> constexpr Score(T&& source) : points(source.points + 10) {}
};

constexpr int evaluate() {
    Score one{4};
    Score two = one;
    const Score& frozen = one;
    Score three(frozen);
    Score four{std::move(one)};
    return two.points + three.points + four.points;
}
static_assert(evaluate() == 22);
int main() {
    return evaluate();
}
