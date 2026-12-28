#include <array>
#include <span>
#include <type_traits>

using Fixed = std::span<int, 2>;
using Dynamic = std::span<int>;

struct Member {
    int id;
};
struct Actor : Member {
    int hp;
};
using ReadOnly = std::span<const int>;
using Scores = std::array<int, 2>;

static_assert(std::is_default_constructible_v<std::span<int, 0>>);
static_assert(!std::is_default_constructible_v<Fixed>);
static_assert(std::is_constructible_v<Fixed, Dynamic>);
static_assert(!std::is_convertible_v<Dynamic, Fixed>);
static_assert(std::is_convertible_v<Fixed, ReadOnly>);
static_assert(!std::is_constructible_v<Dynamic, ReadOnly>);
static_assert(!std::is_constructible_v<Fixed, std::span<int, 3>>);
static_assert(std::is_convertible_v<Scores&, Fixed>);
static_assert(std::is_convertible_v<const Scores&, ReadOnly>);
static_assert(!std::is_constructible_v<Dynamic, const Scores&>);
static_assert(!std::is_constructible_v<Fixed, std::array<int, 3>&>);
static_assert(!std::is_constructible_v<Fixed, int (&)[3]>);
static_assert(!std::is_constructible_v<Fixed, const int*, std::size_t>);
static_assert(std::is_constructible_v<Dynamic, int*, const int*>);
static_assert(!std::is_constructible_v<Dynamic, const int*, int*>);
static_assert(!std::is_constructible_v<std::span<const Member>, Actor*, std::size_t>);

int accept(Fixed values) {
    return values.front() + values.back();
}

int main() {
    int items[] = {4, 7};
    Dynamic dynamic(items);
#if REJECT_CASE == 1
    return accept(dynamic);
#elif REJECT_CASE == 2
    Fixed wrong = {items, 2};
    return wrong[0];
#elif REJECT_CASE == 3
    std::array<int, 3> long_team{3, 4, 5};
    Fixed wrong(long_team);
    return wrong[0];
#elif REJECT_CASE == 4
    const std::array<int, 2> immutable{2, 3};
    Dynamic wrong(immutable);
    return wrong[0];
#elif REJECT_CASE == 5
    std::span<const int> immutable(items);
    Dynamic wrong(immutable);
    return wrong[0];
#elif REJECT_CASE == 6
    Fixed wrong;
    return wrong.size();
#elif REJECT_CASE == 7
    Actor team[2]{};
    std::span<const Member> wrong(team, 2);
    return wrong.size();
#else
    Fixed direct(dynamic);
    return accept(items) + accept(direct) + accept(Fixed{items, 2});
#endif
}
