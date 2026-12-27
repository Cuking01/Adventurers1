#include <type_traits>
template <class T> constexpr int read(T input) {
    constexpr bool numeric = std::is_arithmetic_v<T>;
    if constexpr (numeric) {
        return int(input);
    } else {
        constexpr int extra = T::bonus;
        typename T::score score = input();
        return score + extra;
    }
}
struct Action {
    using score = int;
    static constexpr int bonus = 2;
    constexpr int operator()() const { return 13; }
};
static_assert(read(6) == 6);
int main() {
    return read(8) + read(Action{});
}
