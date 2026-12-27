struct Rule {
    static constexpr int apply(int n) { return n + 3; }
};
constexpr Rule next(int& calls) {
    ++calls;
    return {};
}
constexpr int play() {
    int calls = 0;
    auto a = next(calls).apply;
    auto b = &next(calls).apply;
    auto same = false && (&next(calls).apply == b);
    auto bytes = sizeof(&next(calls).apply);
    return !same && a == b && bytes ? a(calls) + b(1) : 0;
}
static_assert(play() == 9);
int main() {
    return play();
}
