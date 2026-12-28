struct Policy {
    template <class U> static constexpr int score(U x) { return int(x) + 1; }
    static constexpr int read(int n) { return Policy::score(n) + score(2); }
};
static_assert(Policy::read(4) == 8);
int main() {
    return Policy::read(5);
}
