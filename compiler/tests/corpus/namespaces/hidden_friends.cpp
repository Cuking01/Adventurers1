namespace game {
struct Query {};
int score(Query, double) {
    return 20;
}

struct Hero {
    int hp;
    friend int score(Hero unit) { return unit.hp; }
    friend int score(Query, int) { return 1; }
};
struct Fighter : Hero {};
} // namespace game

template <class T> struct Value {
    T value;
    friend int score(Value v) { return v.value; }
};

int main() {
    return score(game::Query{}, 1) + score(game::Fighter{{10}}) + score(Value<int>{12});
}
