struct A {
    int n;
    int score(int hp) const { return n + hp; }
};
struct B {
    int n;
    int score(double mp) const { return n + int(mp * 2); }
};
struct C : A, B {
    using A::score, B::score;
    int score(bool active) const { return active ? 7 : 3; }
    int total() const { return score(3) * 100 + score(2.5) * 10 + score(false); }
};
int main() {
    C c{{1}, {2}};
    return c.total() + c.score(4.0);
}
