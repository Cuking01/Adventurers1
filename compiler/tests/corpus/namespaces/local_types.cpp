namespace game {
struct Base {};
struct Hero : Base {};
constexpr int score(Base) {
    return 4;
}
} // namespace game

template <class T> constexpr int fixed(T value) {
    using Target = game::Hero;
    Target named{};
    auto chosen = game::Hero{};
    const auto& bound = game::Hero{};
    constexpr game::Hero local{};
    return score(named) + score(chosen) + score(bound) + score(local) + score(static_cast<game::Hero>(value));
}

template <class T> constexpr int dependent(T value) {
    using Target = T;
    Target named{};
    auto chosen = value;
    constexpr T local{};
    return score(named) + score(chosen) + score(local) + score(static_cast<T>(game::Hero{}));
}

namespace game {
constexpr int score(Hero) {
    return 11;
}
} // namespace game

static_assert(fixed(game::Hero{}) == 20);
static_assert(dependent(game::Hero{}) == 44);
int main() {
    return fixed(game::Hero{}) + dependent(game::Hero{}) / 2;
}
