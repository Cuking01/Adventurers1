namespace game {
struct Base {};
struct Hero : Base {};

constexpr int read(Base) { return 3; }
constexpr int operator+(Base, int n) { return n + 5; }
} // namespace game

template <class T> struct Party {
    T chosen{}, alternate{};
    game::Hero fixed{};
    constexpr int score() const {
        if (read(get()) != 11 || read(make()) != 11) return -1;
        if (read(makeFixed()) != 3 || read(makeTrailing()) != 3) return -2;
        return read(chosen) + (alternate + 1) + read(fixed) + (fixed + 2);
    }
    constexpr const T& get() const { return chosen; }
    static constexpr T make() { return {}; }
    static constexpr game::Hero makeFixed() { return {}; }
    static constexpr auto makeTrailing() -> game::Hero { return {}; }
};

namespace game {
constexpr int read(Hero) { return 11; }
constexpr int operator+(Hero, int n) { return n + 20; }
} // namespace game

static_assert(Party<game::Hero>{}.score() == 42);

int main() {
    Party<game::Hero> party;
    return party.score();
}
