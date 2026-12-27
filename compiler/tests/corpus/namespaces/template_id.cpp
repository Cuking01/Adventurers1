namespace battle {
struct Actor {
    int hp;
};
template <int N> constexpr int score(Actor a) {
    return a.hp + N;
}
} // namespace battle
namespace base {
template <int N, class T> constexpr int score(T) {
    return 1;
}
} // namespace base
template <class T> constexpr int run(T t) {
    using base::score;
    return score<3>(t) * 10 + base::score<3>(t);
}
static_assert(run(battle::Actor{5}) == 81);
int main() {
    return run(battle::Actor{4});
}
