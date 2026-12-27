int count = 0;
int next() {
    return ++count;
}
template <class T> struct Number {
    T n;
    Number(T v) : n(v) {}
    Number(const Number&) = delete;
    Number(Number&&) = delete;
};
Number<int> fetch() {
    return Number{next()};
}
int main() {
    Number direct{next()};
    auto value = fetch();
    static Number local{next()};
    return direct.n * 1000 + value.n * 100 + local.n * 10 + count;
}
