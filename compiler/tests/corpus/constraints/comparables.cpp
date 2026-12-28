#include <concepts>
struct Pair {
    int low, high;
    constexpr bool operator==(const Pair&) const = default;
};
struct None {};
struct Hidden {
  private:
    ~Hidden() {}
};
struct Move {
    Move(Move&&);
    Move(const Move&) = delete;
};
struct Direct {
    explicit Direct(int);
};
static_assert(std::destructible<int&> && !std::destructible<Hidden>);
static_assert(std::constructible_from<Direct, int> && !std::constructible_from<Direct>);
static_assert(std::move_constructible<Move> && !std::copy_constructible<Move>);
static_assert(std::copy_constructible<int> && std::copy_constructible<int&>);
static_assert(std::equality_comparable<Pair> && !std::totally_ordered<Pair>);
static_assert(!std::equality_comparable<None> && std::totally_ordered<int*>);
static_assert(std::totally_ordered<int&> && std::totally_ordered<const double>);
template <class T> int score(T) {
    return 0;
}
template <std::equality_comparable T> int score(T) {
    return 1;
}
template <std::totally_ordered T> int score(T) {
    return 2;
}
int main() {
    return score(42) * 8 + score(Pair{1, 3}) * 4 + score(None{});
}
