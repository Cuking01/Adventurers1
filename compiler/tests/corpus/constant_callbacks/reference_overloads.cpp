using F = int(int);
constexpr int select(int x) {
    return 2 * x;
}
constexpr double select(double x) {
    return x / 3;
}
struct Transform {
    F& member;
};
constexpr F& choose() {
    return select;
}
constexpr int run(int x) {
    F& f = select;
    Transform g{select};
    return choose()(g.member(f(x)));
}
static_assert(run(3) == 24);
int main() {
    return run(9);
}
