template <class T> int score(T x) {
    return x * 3;
}
struct Policy {
    template <class T> static int score(T x) { return x + 1; }
    static int read(int v) { return Policy::score(v) + score(v) + ::score(v); }
    static int local(int v) {
        auto score = [](int n) { return n * 2; };
        return score(v) + Policy::score(v);
    }
};
int main() {
    return Policy::read(3) + Policy::local(4);
}
