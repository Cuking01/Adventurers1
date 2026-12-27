int copies = 0, initialized = 0;

struct Value {
    int n;
    Value(int v) : n(v) {}
    Value(const Value& other) : n(other.n) { ++copies; }
};
int seed(int x) {
    ++initialized;
    return x;
}
int main() {
    Value base{4};
    auto compute = [=, extra = seed(base.n)] {
        auto add = [&] { return base.n + extra; };
        return add() + base.n;
    };
    base.n = 0;
    auto duplicate = compute;
    int result = compute() + duplicate();
    return 1000 * copies + 100 * initialized + result;
}
