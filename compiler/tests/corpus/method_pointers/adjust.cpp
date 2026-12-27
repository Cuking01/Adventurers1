struct A {
    int a = 2;
};
struct B {
    int b = 3;
    int f() const { return b; }
};
struct D : A, B {
    int total() const { return a + b; }
};
using PM = int (D::*)() const;
using Base = int (B::*)() const;
PM widen(Base fn) {
    return fn;
}
Base narrow(PM fn) {
    return static_cast<Base>(fn);
}
int main() {
    D value;
    PM p = widen(&B::f);
    Base q = narrow(&D::total);
    return (p == &D::f) + (q != nullptr) + !widen(nullptr) + !narrow(nullptr) + (value.*p)() * 10 +
           (value.*q)();
}
