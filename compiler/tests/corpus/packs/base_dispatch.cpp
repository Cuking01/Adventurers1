struct A {
    virtual int first() const = 0;
};
struct B {
    virtual int second() const = 0;
};
template <class... Bases> struct Join : Bases... {
    int k;
    Join(int n) : k(n) {}
    int first() const override { return k; }
    int second() const override { return 2 * k; }
};
int query(const A& a, const B& b) {
    return a.first() + b.second();
}
int main() {
    Join<A, B> j(8);
    return query(j, j);
}
