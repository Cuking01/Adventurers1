#include <concepts>
#include <type_traits>

struct Score { int points; };
struct Attack : Score {};
struct Heal : Score {};
namespace std {
template<> struct common_type<Attack, Heal> { using type = Score; };
template<> struct common_type<Heal, Attack> { using type = Score; };
template<template<class> class A, template<class> class B>
struct basic_common_reference<Attack, Heal, A, B> {
    using type = common_reference_t<A<Score>, B<Score>>;
};
template<template<class> class A, template<class> class B>
struct basic_common_reference<Heal, Attack, A, B> {
    using type = common_reference_t<A<Score>, B<Score>>;
};
}

static_assert(std::same_as<std::common_type_t<const Attack&, Heal&&>, Score>);
static_assert(std::same_as<std::common_reference_t<Attack, Heal>, Score>);
static_assert(std::same_as<std::common_reference_t<Attack&, const Heal&>, const Score&>);
static_assert(std::common_reference_with<Attack&, Heal&>);

int main() {
    Attack hit{{9}};
    Heal aid{{13}};
    std::common_reference_t<Attack&, Heal&> active = aid;
    active.points += hit.points;
    return aid.points;
}
