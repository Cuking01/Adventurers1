struct Position {
    int x;
};
struct Pool {
    int remaining;
    constexpr auto restore() {
        return [this](int n) { remaining += n; };
    }
};
struct Hero : Position, Pool {};
constexpr Pool* pool(Hero* hero) {
    return hero;
}
constexpr int read(const Pool* input) {
    return input->remaining;
}
constexpr int run() {
    Hero hero{{1}, {32}};
    auto* p = pool(&hero);
    auto gain = p->restore();
    gain(7);
    Pool* original = static_cast<Pool*>(&hero);
    return pool(nullptr) == nullptr && original == p ? read(&hero) : 0;
}
static_assert(run() == 39);
int main() {
    return run();
}
