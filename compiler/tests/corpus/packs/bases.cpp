struct A {
    int a;
};
struct B {
    int b;
};
struct C {
    int c;
};
template <class... T> struct Joined : public T... {
    Joined(T... items) : T(items)... {}
};
int main() {
    Joined<A, B, C> g(A{1}, B{2}, C{3});
    return g.a * 100 + g.b * 10 + g.c;
}
