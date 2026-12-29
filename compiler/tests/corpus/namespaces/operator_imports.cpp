namespace game {
struct Hero {};
constexpr int operator+(Hero, double) {
    return 1;
}
} // namespace game

namespace policy {
constexpr int operator+(game::Hero, int n) {
    return n;
}
template <class T> constexpr int score(T value) {
    return value + 10;
}
struct Rule {
    int operator+(int) const { return 1; }
    int run() const { return game::Hero{} + 10; }
};
} // namespace policy

int imported() {
    using policy::operator+;
    return game::Hero{} + 10;
}

int fromNamespace() {
    using namespace policy;
    return game::Hero{} + 11;
}

static_assert(policy::score(game::Hero{}) == 10);
static_assert(game::Hero{} + 10 == 1);

int main() {
    return policy::score(game::Hero{}) + policy::Rule{}.run() + imported() + fromNamespace() +
           (game::Hero{} + 10);
}
