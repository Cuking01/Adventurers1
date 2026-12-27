namespace battle {
struct Actor {
    int hp;
};
constexpr int read(Actor a) {
    return a.hp;
}
} // namespace battle
namespace fallback {
template <class T> constexpr int read(T) {
    return 1;
}
template <class T> constexpr int run(T x) {
    return read(x);
}
} // namespace fallback
template <class T> constexpr int select(T x) {
    using fallback::read;
    return read(x) * 10 + (read)(x);
}
static_assert(fallback::run(battle::Actor{7}) == 7);
static_assert(select(battle::Actor{5}) == 51);
int main() {
    using fallback::read;
    // A target function type does not enable argument-dependent lookup.
    int (*p)(battle::Actor) = &read;
    return select(battle::Actor{9}) * 10 + p({3});
}
