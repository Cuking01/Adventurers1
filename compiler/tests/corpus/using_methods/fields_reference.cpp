struct Owner {
    int n = 1;
};
struct Ref {
    int& n;
    int values[2];
    constexpr Ref(int& x) : n(x), values{3, 4} {}
};
struct Derived : Owner, Ref {
    using Ref::n;
    using Ref::Ref;
    using Ref::values;
};
constexpr int test() {
    int x = 5;
    Derived d(x);
    d.n += d.values[0];
    return x * 10 + d.Owner::n;
}
static_assert(test() == 81);
int main() {
    int n = 9;
    Derived d(n);
    const Derived& v = d;
    v.n += v.values[1];
    return n + test();
}
