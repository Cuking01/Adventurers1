#include <tuple>

namespace game {
template <class T> struct Card {
    int hidden;
    T first, second;
    int* steps;
    template <std::size_t I> constexpr T& get() & {
        *steps = *steps * 10 + I + 1;
        if constexpr (I == 0)
            return second;
        else
            return first;
    }
};
} // namespace game
namespace std {
template <class T> struct tuple_size<game::Card<T>> : integral_constant<size_t, 2> {};
template <size_t I, class T> struct tuple_element<I, game::Card<T>> {
    using type = T;
};
} // namespace std
constexpr int choose() {
    int steps = 0;
    game::Card<int> player{99, 5, 1, &steps};
    auto& [cost, priority] = player;
    priority -= cost;
    ++cost;
    return steps * 100 + player.first * 10 + player.second;
}
static_assert(choose() == 1242);
int main() {
    return choose();
}
