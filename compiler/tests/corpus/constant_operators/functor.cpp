#include <type_traits>

struct Sequence {
    int n;
    constexpr int operator()() { return ++n; }
    constexpr int operator()(int step) { return n += step; }
};

constexpr int steps(Sequence next) {
    int first = next();
    int second = next(3);
    return first * 10 + second;
}

static_assert(steps(Sequence{2}) == 36);
static_assert(std::is_same<int, int>{}());
constexpr auto trait = std::integral_constant<int, 5>{};
static_assert(trait() == 5);
int main() {
    return steps(Sequence{4}) + trait();
}
