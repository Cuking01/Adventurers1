#include <tuple>
namespace game {
struct Scores {
    int hidden, mana, hp;
    template <std::size_t I> constexpr decltype(auto) get() & {
        if constexpr (I == 0)
            return (hp);
        else
            return (mana);
    }
    template <std::size_t I> constexpr int get() && { return I == 0 ? hp + 1 : mana + 2; }
};
} // namespace game
namespace std {
template <> struct tuple_size<game::Scores> : integral_constant<size_t, 2> {};
template <size_t I> struct tuple_element<I, game::Scores> {
    using type = int;
};
} // namespace std
static_assert(std::tuple_size<game::Scores>::value == 2);
constexpr int test() {
    game::Scores t{1, 3, 4};
    auto& [h, m] = t;
    h += 10;
    auto [x, y] = t;
    return h * 100 + m * 10 + x + y;
}
static_assert(test() == 1450);
int main() {
    return test();
}
