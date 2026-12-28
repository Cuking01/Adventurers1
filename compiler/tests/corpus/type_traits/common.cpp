#include <type_traits>

template<class, class... T> struct Joined : std::false_type {};
template<class... T>
struct Joined<std::void_t<std::common_type_t<T...>>, T...> : std::true_type {};

struct Unit { int n; };
struct Hero : Unit {};
using Attack = int(int);

static_assert(!Joined<void>::value);
static_assert(!Joined<void, int, int*, double>::value);
static_assert(!Joined<void, int, double, void>::value);
static_assert(std::is_same_v<std::common_type_t<const int&>, int>);
static_assert(std::is_same_v<std::common_type_t<int&, unsigned, double, const int>, double>);
static_assert(std::is_same_v<std::common_type_t<void, const void>, void>);
static_assert(std::is_same_v<std::common_type_t<int[2], const int[3]>, const int*>);
static_assert(std::is_same_v<std::common_type_t<Attack, Attack&>, Attack*>);
static_assert(std::is_same_v<std::common_type_t<Hero, Unit>, Unit>);
static_assert(std::is_same_v<std::common_type_t<Hero*, const Unit*>, const Unit*>);

template<class A, class B>
constexpr std::common_type_t<A, B> best(A a, B b) {
    return a > b ? a : b;
}

int main() {
    return int(best(4, 5.5) * 2);
}
