struct Base {
    template <class T> static constexpr int score(T) { return 1; }
};
struct Policy : Base {
    static constexpr int read() { return score(4) + Base::score(2); }
    static constexpr int score(int) { return 3; }
};
struct Direct : Base {
    int read() { return score(4); }
    int score(int) { return 5; }
};
static_assert(Policy::read() == 4);
int main() {
    return Policy::read() + Direct{}.read();
}
