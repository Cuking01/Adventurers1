template<class T> struct Policy { int adjust(int v) const { return v + 2; } };
struct Interface : Policy<int> {
    virtual int get() const { return 0; }
};
struct Derived : Policy<char>, Interface {
    int n;
    int get() const override { return Policy<int>::adjust(n); }
};
int read(const Interface& x) { return x.get(); }
int main() {
    Derived d;
    d.n = 40;
    return read(d);
}
