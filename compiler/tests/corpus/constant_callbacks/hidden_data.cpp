struct Base {
    int score = 13;
};
struct Rules : Base {
    static constexpr int score(int n) { return n * 3; }
};
struct Current : Rules {};

constexpr int run() {
    Current left{};
    auto rank = &left.score;
    auto right = &left;
    int raw = right->Base::score;
    return rank(raw) + left.score(4);
}
static_assert(run() == 51);
int main() {
    return run();
}
