enum class Tag { a = 1, b = 2 };
constexpr int operator,(Tag a, Tag b) {
    return 10 * int(a) + int(b);
}
constexpr Tag first(int& trace) {
    trace = trace * 10 + 1;
    return Tag::a;
}
constexpr Tag second(int& trace) {
    trace = trace * 10 + 2;
    return Tag::b;
}
constexpr int score() {
    int n = 0;
    int a = (first(n), second(n));
    auto& ref = (first(n), n);
    ++ref;
    return a * 1000 + n;
}
static_assert(score() == 12122);
int main() {
    return score();
}
