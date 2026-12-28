#include <concepts>
struct Base {};
struct Player : Base {
    int rank;
    const int& value() const;
    void tick();
};
class Hidden : private Base {};
template <class T>
concept Readable = std::derived_from<T, Base> && requires(T& t) {
    { t.rank } -> std::convertible_to<double>;
    { t.value() } -> std::same_as<const int&>;
    { t.tick() } -> std::same_as<void>;
};
template <class T, class U = int>
concept Same = std::same_as<T, U>;
template <class T>
concept Direct = requires(T& t) {
    { t.rank + 1 } -> Same;
};
static_assert(Readable<Player> && !Readable<Base> && !Readable<Hidden>);
static_assert(std::convertible_to<int, double> && !std::convertible_to<int*, int>);
static_assert(Direct<Player> && !Direct<int>);
int main() {
    return 3 * Readable<Player> + 7 * Direct<Player>;
}
