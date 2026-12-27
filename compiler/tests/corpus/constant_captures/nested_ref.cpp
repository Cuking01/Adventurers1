struct Key {
    int weight;
};
constexpr auto make(int* ptr) {
    return [ptr] { return [ptr]() -> int& { return *ptr; }; };
}
constexpr int run() {
    Key key{3};
    auto outer = make(&key.weight);
    auto inner = outer();
    inner() += 4;
    return key.weight;
}
static_assert(run() == 7);
int main() {
    return run();
}
