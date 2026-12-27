struct Numeric {
    template <class T> int score(T x) const { return int(x * 10); }
};
struct Final : Numeric {
    using Numeric::score;
    int score(int x) const { return x + 5; }
};
int main() {
    Final s;
    return s.score(5) + s.score(0.5) + s.score<int>(3);
}
