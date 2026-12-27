struct Count {
    int value;
};
struct Points {
    int value;
    constexpr Points(const Count& n) : value(n.value * 2) {}
};
constexpr int read(Points p) {
    return p.value;
}
constexpr Points make(Count c) {
    return c;
}
constexpr int run() {
    Count amount{7};
    Points points = amount;
    return read(amount) + make(amount).value + points.value;
}
static_assert(run() == 42);
int main() {
    return run();
}
