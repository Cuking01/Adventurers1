struct Base {
    int n;
    int score(int i) const { return n + i; }
};
struct First : Base {
    using Base::score;
    int score(bool active) const { return active ? 5 : 1; }
};
struct Second : First {
    using First::score;
    int score(double ratio) const { return int(ratio * 100); }
};
int main() {
    Second a{{{10}}};
    return a.score(2) + a.score(false) + a.score(0.5);
}
