struct Counter {
    int left;
    constexpr explicit operator bool() { return left-- > 0; }
};
constexpr int run(int n) {
    Counter gate{n};
    int result = 0;
    while (gate)
        result += gate.left;
    Counter again{2};
    for (; again;)
        ++result;
    return result * 10 - gate.left;
}
static_assert(run(4) == 81);
int main() {
    return run(5);
}
