#include <algorithm>

struct Move {
    int score, index;
    constexpr bool operator<(const Move& rhs) const { return score < rhs.score; }
};
struct PreferHigh {
    template <class T> constexpr bool operator()(const T& a, const T& b) const { return b < a; }
};

constexpr Move first{10, 1}, second{12, 2}, same{10, 3};
static_assert(std::max(first, second).index == 2);
static_assert(std::min(first, same).index == 1);
static_assert(std::min(first, second, PreferHigh{}).index == 2);
constexpr int best() {
    Move a{6, 4}, b{8, 7};
    const auto& winner = std::max(a, b);
    b.index += 2;
    return winner.index;
}
static_assert(best() == 9);
int main() {
    return best() + std::max(first, second).index;
}
