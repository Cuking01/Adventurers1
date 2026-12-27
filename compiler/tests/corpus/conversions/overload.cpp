struct Value {
    int v;
    explicit Value(double n) : v(100) {}
    Value(int n) : v(n) {}
};
int select(Value n) { return n.v; }
int select(double n) { return int(n + 1); }
int main() {
    Value v = 8.5;
    Value w(7.5);
    v = 3;
    int (*fn)(Value) = select;
    return select(2) + select(w) + select(v) + fn(4);
}
