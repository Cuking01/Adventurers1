#include <type_traits>

struct Score {
    int points;
};
struct Bonus {
    constexpr operator Score() const { return {8}; }
};
struct View {
    Score* p;
    constexpr operator Score&() const { return *p; }
};

constexpr int rank(Score&& value) { return value.points; }
constexpr int rank(const Score&& value) { return value.points + 10; }

constexpr int choose(bool useBonus) {
    const Score anchor{14};
    Score local{17};
    static_assert(std::is_same_v<decltype(useBonus ? Bonus{} : anchor), const Score>);
    static_assert(std::is_same_v<decltype(useBonus ? anchor : Bonus{}), const Score>);
    static_assert(std::is_same_v<decltype(useBonus ? Bonus{} : local), Score>);
    static_assert(std::is_same_v<decltype(useBonus ? View{&local} : anchor), const Score&>);
    return rank(useBonus ? Bonus{} : anchor);
}

static_assert(choose(true) == 18);
static_assert(choose(false) == 24);

int main() {
    return choose(true) + choose(false);
}
