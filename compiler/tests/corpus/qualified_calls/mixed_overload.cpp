struct Base {
    int score(int* x) { return *x + 3; }
    template <class U> static constexpr int score(U x) { return int(x) + 1; }
};
struct Policy : Base {
    static constexpr int read(int n) { return Policy::score(n) + score(3) + Base::score(2); }
};
static_assert(Policy::read(4) == 12);
int main() {
    int n = 4;
    return Policy::read(n) + Policy{}.score(&n) + Policy::score(1);
}
