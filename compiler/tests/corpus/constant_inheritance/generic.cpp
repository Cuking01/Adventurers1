template <class... F> struct Overload : F... {
    using F::operator()...;
};
template <class... F> Overload(F...) -> Overload<F...>;
struct Hero {
    int hp;
};
constexpr int run() {
    int bonus = 5;
    int calls = 0;
    auto f = Overload{[&calls](int n) {
                          ++calls;
                          return 2 * n;
                      },
                      [bonus](auto x) { return x.hp + bonus; }};
    int total = f(3) + f(Hero{9});
    return total * 10 + calls;
}

static_assert(run() == 201);
int main() {
    return run();
}
