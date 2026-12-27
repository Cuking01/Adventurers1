#include <type_traits>
#include <utility>

namespace battle {
struct Actor {
    int hp;
};
int score(const Actor& actor) {
    return actor.hp;
}
} // namespace battle
template <class T, class = std::void_t<decltype(score(std::declval<const T&>()))>>
int value(const T& x, int) {
    return score(x);
}
template <class T> int value(const T&, double) {
    return 2;
}
int main() {
    return value(battle::Actor{8}, 1) + value(4, 1);
}
