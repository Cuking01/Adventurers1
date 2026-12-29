namespace game {
struct Hero {};
constexpr bool operator==(Hero, double) {
    return false;
}
constexpr int operator<=>(Hero, double) {
    return 1;
}
} // namespace game

namespace policy {
constexpr bool operator==(game::Hero, int) {
    return true;
}
constexpr int operator<=>(game::Hero, int) {
    return -1;
}
template <class T> constexpr int match(T unit) {
    if (unit != 1 || 1 != unit) return 1;
    if (unit < 1 && 1 > unit) return 42;
    return 2;
}
} // namespace policy

static_assert(policy::match(game::Hero{}) == 42);
int main() {
    return policy::match(game::Hero{});
}
