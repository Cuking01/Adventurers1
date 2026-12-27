struct State {
    int n;
    int* value;
};
constexpr int run() {
    State source{3, nullptr};
    source.value = &source.n;
    State snapshot = source;
    *snapshot.value += 5;
    return source.n * 10 + snapshot.n;
}
static_assert(run() == 83);
int main() {
    return run();
}
