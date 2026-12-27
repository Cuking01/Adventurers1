struct Ready {
    bool active;
    constexpr bool operator&&(Ready rhs) const { return active && rhs.active; }
    constexpr bool operator!() const { return !active; }
};
constexpr Ready probe(int& calls) {
    ++calls;
    return Ready{true};
}
constexpr int run() {
    int calls = 0;
    Ready idle{false};
    if (idle && probe(calls)) return -1;
    if (!idle || !probe(calls)) return calls;
    return -2;
}
static_assert(run() == 1);
int main() {
    return run();
}
