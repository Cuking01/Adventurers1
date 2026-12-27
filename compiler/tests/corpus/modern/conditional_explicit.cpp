#include <type_traits>

template <bool Strict> struct Score {
    int points;
    constexpr explicit(Strict) Score(int value) : points(value) {}
    explicit(!Strict) constexpr operator int() const { return points; }
};

static_assert(!std::is_convertible_v<int, Score<true>>);
static_assert(std::is_convertible_v<int, Score<false>>);
static_assert(std::is_convertible_v<Score<true>, int>);
static_assert(!std::is_convertible_v<Score<false>, int>);

constexpr int read(Score<false> value) {
    return static_cast<int>(value);
}
static_assert(read(7) == 7);

int main() {
    Score<false> easy = 8;
    Score<true> checked(2);
    int n = checked;
    return read(easy) * 10 + n;
}
