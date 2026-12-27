struct Fun {
    int base;
    int operator()(int x) const { return x + base; }
};
int twice(int x) {
    return 2 * x;
}
struct Fields {
    Fun callable;
    int (*fn)(int);
    int n;
    int& ref() { return n; }
};
int main() {
    auto call = &Fun::operator();
    Fields value{{4}, twice, 1};
    auto method = &Fields::ref;
    (value.*method)() += (value.*&Fields::fn)(6);
    return (value.callable.*call)(2) + (value.*&Fields::callable)(value.n);
}
