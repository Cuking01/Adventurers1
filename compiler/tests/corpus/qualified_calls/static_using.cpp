struct Base {
    template <class U> static int score(U n) { return n + 2; }
};
struct Policy : Base {
    using Base::score;
    static int score(double) { return 7; }
    static int read() { return Policy::score(3) + score(4.0); }
};
int main() {
    return Policy::read() + Policy::score<int>(2);
}
