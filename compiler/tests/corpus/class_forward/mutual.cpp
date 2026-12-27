template <class T> struct Unit;
template <class T> struct Effect;
using Current = Unit<int>;
using Boost = Effect<int>;
int total(const Current& actor);

template <class V> struct Unit {
    V score;
    Effect<V>* active;
};

template <class V> struct Effect {
    Unit<V>* target;
    V bonus;
};

int total(const Current& actor) {
    return actor.score + (actor.active->target == &actor ? actor.active->bonus : 0);
}

int main() {
    Current hero{16, nullptr};
    Boost effect{&hero, 9};
    hero.active = &effect;
    int before = total(hero);
    hero.score += hero.active->bonus;
    return before * 100 + total(hero);
}
