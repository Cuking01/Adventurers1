#include <array>
#include <concepts>
#include <tuple>
#include <utility>

namespace game {
struct Plain { int score; };
void swap(Plain&, Plain&) = delete;
struct NoMove {
    NoMove(const NoMove&);
    NoMove(NoMove&&) = delete;
    NoMove& operator=(const NoMove&);
    NoMove& operator=(NoMove&&) = delete;
};
struct Meter {
    int n;
    Meter& operator=(const Meter&) = delete;
};
constexpr void swap(Meter& a, Meter& b) {
    std::ranges::swap(a.n, b.n);
}
}

// A deleted ADL overload blocks ordinary swap. ranges::swap can still
// fall back to moving an otherwise assignable object.
static_assert(!std::is_swappable_v<game::Plain> && std::swappable<game::Plain>);

using Pair = std::pair<int, const int>;
using Tuple = std::tuple<const int, int>;
static_assert(!std::swappable<Pair> && !std::swappable<Tuple>);
static_assert(!std::is_copy_assignable_v<Pair> && !std::is_move_assignable_v<Pair>);
static_assert(!std::is_copy_assignable_v<Tuple> && !std::is_move_assignable_v<Tuple>);
static_assert(!std::swappable<std::array<const int, 3>>);
static_assert(std::swappable<std::array<const int, 0>>);
static_assert(std::swappable<std::tuple<int&, int&>> && std::swappable<std::pair<int&, int&>>);
// The aggregate itself may have a copy fallback even if its element
// explicitly deletes moves. Ordinary swap must still reject it.
static_assert(!std::is_swappable_v<std::array<game::NoMove, 2>>);
static_assert(!std::is_swappable_v<std::pair<game::NoMove, int>>);
static_assert(!std::is_swappable_v<std::tuple<game::NoMove, int>>);
static_assert(std::swappable<std::pair<game::Meter, int>>);
static_assert(std::swappable<std::tuple<game::Meter, int>>);
static_assert(std::swappable<std::array<game::Meter, 1>>);

constexpr int counters() {
    game::Plain low{1}, high{5};
    std::ranges::swap(low, high);
    if (low.score != 5 || high.score != 1) return -2;
    int x = 1, y = 2, z = 3, w = 4;
    std::pair<int&, int&> before{x, y}, after{z, w};
    std::ranges::swap(before, after);
    if (x != 3 || y != 4 || z != 1 || w != 2) return -1;
    std::array<game::Meter, 1> a{game::Meter{1}}, b{game::Meter{2}};
    std::ranges::swap(a, b);
    std::pair<game::Meter, int> first{game::Meter{3}, 4}, second{game::Meter{5}, 6};
    std::ranges::swap(first, second);
    std::tuple<game::Meter, int> left{game::Meter{7}, 8}, right{game::Meter{9}, 10};
    std::ranges::swap(left, right);
    return a[0].n + first.first.n + second.second + std::get<0>(left).n + std::get<1>(right);
}
static_assert(counters() == 28);
int main() { return counters(); }
