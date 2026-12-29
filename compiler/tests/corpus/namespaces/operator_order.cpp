namespace game {
struct Base {};
struct Hero : Base {};
constexpr int operator+(Base, int n) {
    return n;
}
constexpr int operator-(Base) {
    return 10;
}
} // namespace game

constexpr int before() {
    return game::Hero{} + 10;
}
template <class T> constexpr int fixed(T) {
    game::Hero target{};
    return -target;
}
template <class T> constexpr int apply(T hero) {
    return hero + 10;
}

namespace game {
constexpr int operator+(Hero, int) {
    return 11;
}
constexpr int operator-(Hero) {
    return 11;
}
} // namespace game

static_assert(before() == 10);
static_assert(fixed(0) == 10);
static_assert(apply(game::Hero{}) == 11);

int main() {
    return before() + fixed(0) + apply(game::Hero{}) + -game::Hero{};
}
