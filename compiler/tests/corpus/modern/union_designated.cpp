#include <type_traits>
struct Point {
    int x, y;
};
union Target {
    int index;
    Point tile;
    int slots[3];
};
template <class T> union Value {
    T item;
    int fallback;
};
int choose(Target p) {
    return p.tile.x * 10 + p.tile.y;
}
int main() {
    Target t{.slots = {1, 2, 3}};
    Value value{3.25};
    static_assert(std::is_same_v<decltype(value), Value<double>>);
    auto a = choose({.tile = {.x = 3, .y = 8}});
    return a + t.slots[1] + int(value.item * 4);
}
