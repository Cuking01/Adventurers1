struct A {
    int n;
    int square() const { return n * n; }
    int twice() const { return n * 2; }
};
using F = int (A::*)() const;
F first = &A::twice;
F operations[] = {&A::square, nullptr, &A::twice};
F get(bool b) {
    return b ? first : nullptr;
}
int main() {
    A a{4};
    int sum = 0;
    for (auto p : operations)
        if (p) sum += (a.*p)();
    F p = get(true);
    return sum + (first == p) * 4 + !get(false) + (a.*p)();
}
