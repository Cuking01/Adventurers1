struct Pair {
    int n;
    constexpr int twice() const { return n * 2; }
    constexpr int five() const { return n * 5; }
};
using M = int (Pair::*)() const;
struct Entry {
    M op;
    int number;
};
constexpr Entry rows[] = {{&Pair::twice, 1}, {&Pair::five, 2}, {nullptr, 4}};
constexpr M ops[] = {&Pair::five, &Pair::twice, nullptr};
constexpr int run(Pair pair, bool check) {
    int total = 0;
    for (int i = 0; i < 3; ++i) {
        if (check ? rows[i].op != nullptr : i < 2) total += (pair.*rows[i].op)() * rows[i].number;
        if (check ? ops[i] != nullptr : i < 2) total += (pair.*ops[i])();
    }
    return total;
}
static_assert(run(Pair{2}, false) == 38);
int main() {
    return run(Pair{6}, true);
}
