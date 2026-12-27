struct X {
    int n;
};
struct Y {
    int v;
};
struct Pair : X, Y {
    constexpr int value() const { return n + v; }
};
constexpr Pair* from(Y* p) {
    return static_cast<Pair*>(p);
}
constexpr int run() {
    Pair t{{5}, {8}};
    Y& y = t;
    Pair& ref = static_cast<Pair&>(y);
    ref.n += 1;
    auto* p = from(&y);
    p->v += 3;
    return p->value() + (&ref == &t);
}
static_assert(run() == 18);
static_assert(from(nullptr) == nullptr);
int main() {
    return run();
}
