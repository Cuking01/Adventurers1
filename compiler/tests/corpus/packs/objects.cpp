struct Sum {
    int v;
    Sum operator+(int x) const { return Sum{v * 2 + x}; }
};
template <class... Ts> struct Score {
    static int compute(Ts... xs) { return (Sum{1} + ... + xs).v; }
};
template <class... Ts> using Clone = Score<Ts...>;
template <class F, class... Ts> void visit(F f, Ts&... args) {
    (f(args), ...);
}
int main() {
    int a = 3, b = 4;
    visit([](int& x) { x *= 2; }, a, b);
    return Score<>::compute() + Clone<int, int>::compute(a, b);
}
