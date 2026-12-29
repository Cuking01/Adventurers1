#include <type_traits>
struct Point {
    int x, y;
    constexpr int value() const { return x * 2 + y; }
};
template<Point P> struct Tag {
    static constexpr int read() { return P.value(); }
    static constexpr const Point* address() { return &P; }
};
constexpr Point start{2, 5};
using First = Tag<start>;
using Same = Tag<Point{1 + 1, 5}>;
using Other = Tag<Point{3, 5}>;
static_assert(std::is_same_v<First, Same>);
static_assert(!std::is_same_v<First, Other>);
static_assert(First::read() == 9 && Other::read() == 11);

template<auto P> constexpr const Point* address() { return &P; }
template<Point... P> constexpr int sum() { return (P.value() + ... + 0); }
static_assert(First::address() == address<Point{2, 5}>());
static_assert(sum<start, Point{3, 5}>() == 20);

int main() {
    auto one = First::address();
    auto two = address<start>();
    if (one != two || one == Other::address()) return 1;
    return sum<start, Point{3, 5}>() + one->value() + Other::read() + one->x;
}
