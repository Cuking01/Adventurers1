#include <type_traits>
#include <utility>

namespace game {
struct Locked { const int key; };
struct Score {
    int hp;
    Score& operator=(const Score&) = delete;
};
void swap(Score& a, Score& b) {
    std::swap(a.hp, b.hp);
}
struct Left {};
struct Right {};
void swap(Left&, Right&);
}

static_assert(std::is_swappable_v<int> && std::is_swappable_v<int[2][3]>);
static_assert(!std::is_swappable_v<void> && !std::is_swappable_v<const int>);
static_assert(std::is_swappable_with_v<int&, int&> && !std::is_swappable_with_v<int, int>);
static_assert(!std::is_swappable_with_v<int&, double&>);
static_assert(!std::is_swappable_with_v<game::Left&, game::Right&>);
static_assert(std::is_swappable_v<game::Score> && std::is_swappable_v<game::Score[2]>);
static_assert(!std::is_swappable_v<game::Locked> && !std::is_swappable_v<game::Locked[2]>);

int main() {
    game::Score a[]{{6}, {8}}, b[]{{4}, {1}};
    std::swap(a, b);
    return a[0].hp * 10 + b[1].hp;
}
