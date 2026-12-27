template <class T> constexpr int twice(T value) {
    return 2 * value;
}
constexpr int run(int n) {
    auto a = [=] {
        auto value = n + 1;
        decltype(value) copy = value + 2;
        return twice<decltype(value)>(copy);
    };
    return a();
}
constexpr int score = run(3);
static_assert(score == 12);
int main() {
    return score + run(1);
}
