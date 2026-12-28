#include <concepts>
template <class T> struct Score {
    T value;
    constexpr int rank() const { return 1; }
    constexpr int rank() const
        requires std::integral<T>
    {
        return 2;
    }
    constexpr int rank() const
        requires std::signed_integral<T>
    {
        return 3;
    }
    constexpr int bonus(int k) const
        requires requires(T v) { v.score; }
    {
        return value.score + k;
    }
    static constexpr int weight(int n) { return n; }
    static constexpr int weight(int n)
        requires std::integral<T>
    {
        return 2 * n;
    }
    constexpr int operator()(int x) const { return x; }
    constexpr int operator()(int x) const
        requires std::integral<T>
    {
        return x + int(value);
    }
};
struct Player {
    int score;
};
template <class X>
concept HasBonus = requires(X x) { x.bonus(2); };
static_assert(HasBonus<Score<Player>> && !HasBonus<Score<int>>);
static_assert(Score<double>{3}.rank() == 1 && Score<unsigned>{3}.rank() == 2 && Score<int>{3}.rank() == 3);
static_assert(Score<double>::weight(2) == 2 && Score<int>::weight(2) == 4);
int main() {
    Score<int> a{7};
    Score<Player> b{{8}};
    return a.rank() + a(5) + b(2) + b.bonus(2) + a.weight(1);
}
