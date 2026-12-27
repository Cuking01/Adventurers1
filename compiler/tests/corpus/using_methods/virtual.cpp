struct Padding {
    int marker = 39;
};
struct Root {
    virtual int score(int n) const { return n; }
    int score(double n) const { return int(n * 10); }
};
struct Expose : Padding, Root {
    using Root::score;
};
struct Derived : Expose {
    int score(int n) const override { return n + marker; }
};
int use(const Expose& x) {
    return x.score(3) + x.score(2.5);
}
int main() {
    Derived obj;
    return use(obj);
}
