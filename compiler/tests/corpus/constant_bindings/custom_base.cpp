#include <tuple>

struct Prefix {
    int tag;
};
struct Stats {
    int hp, mp, cost;
    template <std::size_t I> constexpr const int& get() const& {
        if constexpr (I == 0)
            return mp;
        else
            return hp;
    }
};
struct Entry : Prefix, Stats {};
// A non-type indexed member template takes precedence over ADL.
template <std::size_t I> constexpr int get(const Entry&) {
    return -1;
}
namespace std {
template <> struct tuple_size<Entry> : integral_constant<size_t, 2> {};
template <size_t I> struct tuple_element<I, Entry> {
    using type = int;
};
} // namespace std
constexpr int inspect() {
    Entry team[] = {{{3}, {4, 5, 6}}, {{6}, {7, 8, 9}}};
    int sum = 0;
    for (const auto& [mana, health] : team) {
        static_assert(std::is_same_v<decltype(mana), const int>);
        static_assert(std::is_same_v<decltype((health)), const int&>);
        sum += mana * 10 + health;
    }
    return sum;
}
static_assert(inspect() == 141);
int main() {
    return inspect();
}
