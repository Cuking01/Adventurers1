struct Counter {
    int n = 7;
    int add(int x) { return n += x; }
    int add(int x) const { return n + x + 10; }
    double add(double x) { return x * 3; }
};
using Write = int (Counter::*)(int);
using Read = int (Counter::*)(int) const;
int consume(Write member, Counter& v) {
    return (v.*member)(2);
}
int main() {
    Counter c;
    auto set = static_cast<Write>(&Counter::add);
    (c.*set)(3);
    Read get = &Counter::add;
    double (Counter::*mul)(double) = &Counter::add;
    int r = consume(&Counter::add, c);
    return r + (c.*get)(1) + int((c.*mul)(2.0));
}
