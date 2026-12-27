struct Count {
    int n;
};
struct Target {
    const int* address;
};
struct Empty {};
constexpr int value(Count c) {
    return c.n;
}
constexpr int value(Target t) {
    return *t.address + 1;
}
constexpr int value(Empty) {
    return 9;
}
constexpr int scale(Count) {
    return 0;
}
constexpr int scale(double) {
    return 1;
}
constexpr int run(int n) {
    return value({7}) * 100 + value({&n}) * 10 + scale({2});
}
static_assert(run(3) == 741);
int main() {
    return run(4);
}
