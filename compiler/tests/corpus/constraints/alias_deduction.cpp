#include <concepts>
#include <ranges>
template <class R>
    requires std::is_array_v<std::remove_reference_t<R>>
int identify(R&&, std::ranges::iterator_t<R> middle) {
    return *middle;
}
template <class T> using Item = decltype(T::score);
struct Player {
    int score;
};
template <class T> int add(T x, Item<T> y) {
    return x.score + y;
}
template <class T>
concept CanAdd = requires(T v) { add(v, 2); };
static_assert(CanAdd<Player> && !CanAdd<int>);
int main() {
    int input[]{1, 2};
    return identify(input, input + 1) + add(Player{3}, true);
}
