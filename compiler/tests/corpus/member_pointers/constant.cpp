struct Pair {
    int a, b;
};
constexpr int Pair::*chosen = &Pair::b;
constexpr int use(int Pair::*which) {
    Pair p{2, 3};
    if (which == nullptr) return 0;
    p.*which += 5;
    return p.a * 10 + (&p)->*which;
}
static_assert(use(chosen) == 28);
static_assert(use(nullptr) == 0);
static_assert(use(&Pair::a) == 77);
int main() {
    return use(chosen) + use(&Pair::a);
}
