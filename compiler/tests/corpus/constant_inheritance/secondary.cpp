struct Marker {
    int n;
};
struct Score {
    int n;
    constexpr operator int() const { return n; }
    constexpr int& adjust(int delta) {
        n += delta;
        return n;
    }
};
struct Actor : Marker, Score {
    int bonus;
    constexpr int total() const { return Marker::n + Score::n + bonus; }
};
constexpr Actor sample{{9}, {14}, 3};
constexpr int original = sample;
constexpr int run() {
    Actor actor = sample;
    actor.adjust(7) += 4;
    return actor.total() * 100 + actor.Marker::n + actor.Score::n;
}
static_assert(original == 14);
static_assert(run() == 3734);
int main() {
    return run();
}
