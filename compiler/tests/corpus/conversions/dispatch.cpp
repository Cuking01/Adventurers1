struct Left { int other; };
struct Tag {
    virtual operator int() const = 0;
};
struct Score : Left, Tag {
    int n;
    Score(int v) : n(v) {}
    operator int() const override { return n; }
};
struct Weighted : Score {
    Weighted(int v) : Score(v) {}
    operator double() const { return n * 1.5; }
};
int score(const Tag& x) { return x; }
int main() {
    Weighted x(8);
    double value = x;
    int n = x;
    return score(x) * 4 + n + int(value);
}
