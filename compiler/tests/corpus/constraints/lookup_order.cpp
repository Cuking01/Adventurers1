template <class T>
concept Scorable = requires(T x) { score(x); };
template <class T> int value(T) {
    return 40;
}
template <Scorable T> int value(T x) {
    return score(x);
}

int score(int) {
    return 1;
}
namespace game {
struct Hero {};
int score(Hero) {
    return 2;
}
} // namespace game
static_assert(!Scorable<int>);
static_assert(Scorable<game::Hero>);
int main() {
    return value(1) + value(game::Hero{});
}
