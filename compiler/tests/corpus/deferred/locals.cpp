namespace library {
template <class T> using Alias = T;
template <int N, class... Args> int sum(Args... args) {
    using Value = Alias<int>;
    static int calls = 0;
    Value base = ++calls;
    int count = N;
    while (--count > 0)
        base += count;
    auto scale = [base](int x) { return x + base; };
    return (scale(args) + ...);
}
} // namespace library
int main() {
    int a = library::sum<2>(3, 4);
    int b = library::sum<2>(3, 4);
    return a * 10 + b;
}
