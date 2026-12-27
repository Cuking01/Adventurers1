template<class T>
struct Field {
    T score;
    void assign(T value) { score = value; }
    T get() const { return score; }
    static int visit(int x) { return x + 1; }
    static int visit(double x) { return int(x * 10); }
};
template<class T> struct Rule {
    virtual int value(T t) const { return int(t) * 2; }
};
int main() {
    Field<const int> a{7};
    Field<int> b{42};
    b.assign(8);
    int (*fn)(double) = Field<int>::visit;
    const Rule<double> r;
    return a.get() + b.get() + fn(2.5) + Field<int>::visit(1) + r.value(3.5);
}
