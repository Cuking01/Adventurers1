namespace game {
struct Base {};
struct Hero : Base {};

constexpr int operator++(Base&, int) {
    return 2;
}
} // namespace game

template <class T> struct Box {
    T value;
};

template <class T> constexpr int score(T x) {
    Box<T> box{x};
    game::Hero fixed{};
    return x++ + (x)++ + (*&x)++ + box.value++ + (fixed)++;
}

namespace game {
constexpr int operator++(Hero&, int) {
    return 10;
}
} // namespace game

static_assert(score(game::Hero{}) == 42);
int main() {
    return score(game::Hero{});
}
