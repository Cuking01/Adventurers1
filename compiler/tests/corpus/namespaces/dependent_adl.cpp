namespace game {
struct Base {};
struct Hero : Base {};
constexpr int score(Base) {
    return 10;
}
} // namespace game

template <class T> constexpr int fixed(T) {
    return score(game::Hero{});
}

template <class T> constexpr int apply(T x) {
    return score(x);
}

template <class T> constexpr int construct() {
    return score(T{});
}

namespace game {
constexpr int score(Hero) {
    return 16;
}
} // namespace game

static_assert(fixed(0) == 10);
static_assert(apply(game::Hero{}) == 16);
static_assert(construct<game::Hero>() == 16);

int main() {
    return fixed(0) + apply(game::Hero{}) + construct<game::Hero>();
}
