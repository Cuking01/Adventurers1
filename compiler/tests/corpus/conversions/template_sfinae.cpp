#include <type_traits>
struct Key {
    int value;
    template <class T, class = std::enable_if_t<std::is_integral_v<T>>> constexpr operator T() const {
        return T(value);
    }
};
struct Missing {
    template <class T, class = typename T::value_type> operator T() const;
    constexpr operator double() const { return 2.5; }
};
struct Move {
    template <class T> constexpr operator T() & { return T(4); }
    template <class T> constexpr operator T() && { return T(6); }
};
struct Ambiguous {
    template <class T> operator T() const;
    template <class T> operator T&() const;
};
static_assert(std::is_convertible_v<Key, int>);
static_assert(!std::is_convertible_v<Key, double>);
static_assert(!std::is_convertible_v<Ambiguous, int>);
static_assert(std::is_convertible_v<Ambiguous, int&>);
static_assert(std::is_convertible_v<Missing, int>);
int main() {
    Move move;
    int a = move;
    int b = Move{};
    int c = Missing{};
    return a + b + c + int(Key{5});
}
