struct B {
    static constexpr int choose(bool large) { return large ? 2 : 1; }
};
struct A {
    int n;
    constexpr int choose(int units) const { return n * units; }
};
struct Policy : A, B {
    using A::choose;
    using B::choose;
};
constexpr int run() {
    Policy p{{8}, {}};
    return p.choose(3) + p.choose(true);
}

static_assert(run() == 26);
int main() {
    return run();
}
