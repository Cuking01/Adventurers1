int trace = 0;
template <int N> struct Step {
    Step(int v) { trace = trace * 10 + v; }
    ~Step() { trace = trace * 10 + N; }
};
template <int... Ns> struct Chain : Step<Ns>... {
    Chain(int first) : Step<Ns>(first + Ns)... {}
};
int main() {
    { Chain<1, 2, 3> c(4); }
    { Chain<> e(1); }
    return trace;
}
