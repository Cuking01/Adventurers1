#include <type_traits>
template <class T, class = void> struct HasScore {
    static constexpr bool value = false;
};
template <class T> struct HasScore<T, std::void_t<typename T::score_type>> {
    static constexpr bool value = true;
};
struct Target {
    using score_type = int;
};
struct Empty {};
static_assert(HasScore<Target>::value);
static_assert(!HasScore<int>::value);
static_assert(!HasScore<Empty>::value);
int main() {
    return HasScore<Target>::value * 2 + HasScore<Empty>::value;
}
