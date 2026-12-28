struct Base {
    template <class U> static int score(U n) { return n + 1; }
};
struct Left : Base {};
struct Right : Base {};
struct Policy : Left, Right {
    static int read() { return score(2) + Base::score(3); }
};
int main() {
    return Policy::read() + Policy::score(4);
}
