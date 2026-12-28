namespace game {
template <class T> struct Stats {
    T hp;
};
struct Fighter : Stats<int> {};
} // namespace game
template <class T> using Recorded = const game::Stats<T>;
template <class T> using Target = game::Stats<T>*;
template <class T> int read(Recorded<T>& value) {
    return value.hp;
}
template <class T> void drain(Target<T> value) {
    --value->hp;
}
template <template <class> class Record, class T> int inspect(const Record<T>& value) {
    return value.hp;
}

template <class T> struct Snapshot {
    T hp;
    Snapshot(const game::Stats<T>& source) : hp(source.hp) {}
};

int main() {
    game::Fighter hero{{15}};
    Snapshot saved(hero);
    drain(&hero);
    return saved.hp * 1000 + read(hero) * 10 + inspect(hero);
}
