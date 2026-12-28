#include <concepts>
template <class T>
concept Scored = requires(T t) { t.score; };
struct Player {
    int score;
};
struct Picker {
    int base;
    template <class T> int operator()(T) const { return base; }
    template <class T>
        requires Scored<T>
    int operator()(T item) const {
        return base + item.score;
    }
    template <class T>
    int rate(T t) const
        requires std::integral<T>
    {
        return t + base;
    }
    template <class T>
    int rate(T t) const
        requires std::signed_integral<T>
    {
        return t + 2 * base;
    }
};
template <class T>
    requires std::integral<T>
constexpr int choose(T) {
    return 1;
}
constexpr int choose(int) {
    return 2;
}
static_assert(choose(1) == 2 && choose(1u) == 1);
int main() {
    Picker a{3};
    return a(Player{8}) + a(7) + a.rate(1u) + a.rate(2);
}
