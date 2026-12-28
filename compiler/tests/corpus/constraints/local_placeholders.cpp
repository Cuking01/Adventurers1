#include <concepts>
#include <type_traits>

namespace game {
struct Score {
    int value;
};
template <class T>
concept Rated = requires(const T& x) {
    { x.value } -> std::same_as<const int&>;
};
} // namespace game
using game::Rated;
constexpr std::same_as<int> auto start = 7;
constexpr std::same_as<const int&> decltype(auto) alias = (start);
static_assert(&alias == &start);

struct Stat {
    static constexpr std::integral auto value = 8;
    constexpr Rated auto read() const { return game::Score{value}; }
};
constexpr std::integral auto total(int bonus) {
    int weights[] = {start, Stat{}.read().value, bonus};
    std::integral auto count{0};
    for (std::integral auto& n : weights) {
        std::same_as<int> auto* p = &n;
        std::same_as<int&> auto&& lvalue = n;
        std::same_as<int&> decltype(auto) ref = (*p);
        ++ref;
        count += lvalue;
    }
    return count;
}
static_assert(total(2) == 20);

int main() {
    const std::integral auto value = total(5);
    std::same_as<const int> auto& view = value;
    if (std::same_as<decltype(view)> decltype(auto) other = (view); other > 0) return other;
    return 0;
}
