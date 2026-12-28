#include <concepts>

struct Point {
    int value = 3;
    constexpr bool operator==(const Point&) const = default;
};
struct Raw { int value; };
struct Explicit {
    int value;
    explicit constexpr Explicit(int n) : value(n) {}
};
struct User {
    int value;
    constexpr User() : value(7) {}
};
using Fn = void(int);

static_assert(std::default_initializable<int> && !std::default_initializable<const int>);
static_assert(std::default_initializable<int[2]> && !std::default_initializable<const int[2]>);
static_assert(!std::default_initializable<int&> && !std::default_initializable<void>);
static_assert(!std::default_initializable<Fn> && !std::default_initializable<const Raw>);
static_assert(std::default_initializable<const Point> && std::default_initializable<const User>);
static_assert(std::copyable<Explicit> && !std::semiregular<Explicit>);
static_assert(std::semiregular<Raw> && !std::regular<Raw>);
static_assert(std::regular<Point> && !std::regular<const Point>);
static_assert(!std::regular<int&> && !std::regular<int[2]>);

template<class T> constexpr int level(T) { return 0; }
template<std::semiregular T> constexpr int level(T) { return 1; }
template<std::regular T> constexpr int level(T) { return 2; }
int main() {
    return level(Explicit(9)) + 10 * level(Raw{1}) + level(Point{});
}
