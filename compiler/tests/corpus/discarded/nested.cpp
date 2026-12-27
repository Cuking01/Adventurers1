#include <type_traits>
struct Unit {
    using value_type = int;
    int strength;
};
template <class T> constexpr int rate(T t) {
    if constexpr (std::is_same_v<T, int>) {
        return t + 1;
    } else {
        using Value = typename T::value_type;
        Value bonus = 3;
        return t.strength + bonus;
    }
}
static_assert(rate(2) == 3);
static_assert(rate(Unit{7}) == 10);
int main() {
    return rate(12) + rate(Unit{16});
}
