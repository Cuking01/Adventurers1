#include <type_traits>

using Eval = int(int);
constexpr int add(int n) {
    return n + 3;
}
constexpr double add(double n) {
    return n + 0.5;
}
constexpr int twice(int n) {
    return 2 * n;
}
constexpr Eval& score = add;
constexpr Eval&& boost = twice;
constexpr Eval& select(bool high) {
    return high ? boost : score;
}
struct Policy {
    static constexpr auto& basic = score;
    static constexpr Eval& advanced = select(true);
};
constexpr auto& chain = Policy::advanced;
constexpr auto through = &chain;
constexpr Eval& action = score;

static_assert(std::is_same_v<decltype(Policy::basic), Eval&>);
static_assert(std::is_same_v<decltype(boost), Eval&&>);
static_assert(std::is_same_v<decltype((boost)), Eval&>);
static_assert(Policy::basic(4) == 7 && through(5) == 10 && chain(2) == 4);
static_assert(&Policy::advanced == &twice);

int main() {
    return action(through(Policy::basic(boost(3))));
}
