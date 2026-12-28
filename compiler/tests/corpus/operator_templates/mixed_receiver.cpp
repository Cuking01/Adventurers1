struct Base {
    int offset;
    constexpr int operator-(int n) const { return offset - n; }
};
struct Prefix {
    int ignored;
};
struct Derived : Prefix, Base {
    int n;
};
int operator-(const Derived& x, int n) {
    return x.n - n;
}
struct Expose : Prefix, Base {
    using Base::operator-;
};
int operator-(const Expose& x, double n) {
    return x.offset + int(n);
}
int main() {
    Derived a{{90}, {5}, 8};
    Expose b{{80}, {7}};
    return 100 * (a - 2) + 10 * (b - 3) + (b - 2.0);
}
