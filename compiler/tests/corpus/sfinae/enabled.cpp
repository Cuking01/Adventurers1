#include <type_traits>
struct Skill {
    static constexpr bool enabled = true;
};
struct Muted {
    static constexpr bool enabled = false;
};
class Secret {
    static constexpr bool enabled = true;
};
struct Missing {};

template <class T, std::enable_if_t<T::enabled, int> = 0> constexpr int use(int) {
    return 5;
}
template <class T> constexpr int use(double) {
    return 1;
}
template <class T, class = void> struct CanUse : std::false_type {};
template <class T> struct CanUse<T, std::enable_if_t<T::enabled>> : std::true_type {};
static_assert(CanUse<Skill>::value && use<Skill>(1) == 5);
static_assert(!CanUse<Muted>::value && !CanUse<Missing>::value);
static_assert(!CanUse<Secret>::value);
int main() {
    return use<Skill>(1) + use<Muted>(1) + use<Secret>(1) + use<Missing>(1);
}
