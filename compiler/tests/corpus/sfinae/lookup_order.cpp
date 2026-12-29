template <class T> auto read(T x, int) -> decltype(score(x)) {
    return score(x);
}
template <class T> int read(T, double) {
    return 40;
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
int main() {
    return read(1, 0) + read(game::Hero{}, 0);
}
