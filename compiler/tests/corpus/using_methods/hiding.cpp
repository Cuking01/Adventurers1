struct Base {
    int score(int) const { return 20; }
    int score(double) const { return 5; }
};
struct Child : Base {
    using Base::score;
    int score(int) const { return 40; }
};
int main() {
    Child c;
    return c.score(1) + c.score(1.0) + c.Base::score(0);
}
