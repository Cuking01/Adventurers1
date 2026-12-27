template <class F> int run(F f) {
    return f.template operator()<4>(5);
}
int main() {
    int s = 9;
    auto add = [&s]<int base = 1>(int n) mutable {
        s += base;
        return s + n;
    };
    int q = add(1);
    int r = add.operator()<7>(2);
    int t = run(add);
    return q * 100 + r * 10 + t;
}
