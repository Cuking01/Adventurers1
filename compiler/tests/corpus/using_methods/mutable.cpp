template <class... F> struct Steps : F... {
    using F::operator()...;
};
template <class... F> Steps(F...) -> Steps<F...>;
int main() {
    auto f = Steps{[n = 3](int x) mutable { return n += x; }, [n = 8](int x) { return n + x; }};
    int a = f(2);
    const auto& g = f;
    int b = g(1);
    return a * 100 + b * 10 + f(1);
}
