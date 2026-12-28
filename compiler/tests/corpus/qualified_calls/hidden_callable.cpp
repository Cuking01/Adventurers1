struct Base {
    template <class T> static int score(T) { return 1; }
};
struct Policy : Base {
    int read() { return score(4); }
    struct Rank {
        int operator()(int v) { return 2 * v; }
    };
    Rank score;
};
int main() {
    return Policy{}.read();
}
