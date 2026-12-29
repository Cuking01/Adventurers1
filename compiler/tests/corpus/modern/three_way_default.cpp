#include <compare>
#include <limits>
#include <type_traits>

struct Group {
    int id;
    auto operator<=>(const Group&) const = default;
};
struct Score : Group {
    int flags[2];
    double value;
    auto operator<=>(const Score&) const = default;
};
struct Empty {
    auto operator<=>(const Empty&) const = default;
};
constexpr Score a{{1}, {4, 2}, 6.5}, b{{1}, {4, 2}, 7.5}, c{{1}, {4, 3}, 1.0};
static_assert(a < b && b <= b && b < c && c >= a);
static_assert(a == a && b != c);
static_assert(Empty{} == Empty{} && (Empty{} <=> Empty{}) == 0);
static_assert(std::is_same_v<decltype(a <=> b), std::partial_ordering>);
int main() {
    Score first = a;
    Score second = b;
    if (first == second || first > second) return 1;
    second.value = std::numeric_limits<double>::quiet_NaN();
    if ((first <=> second) != std::partial_ordering::unordered) return 2;
    if (first >= second || first <= second || first == second) return 3;
    second.flags[1] = 1;
    if (first <= second) return 4;
    second.id = 2;
    return first < second ? 42 : 5;
}
