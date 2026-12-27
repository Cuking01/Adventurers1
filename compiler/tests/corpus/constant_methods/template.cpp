struct Scale {
    int n;
    constexpr int apply(int x) const { return n * x; }
    constexpr double apply(double x) const { return n + x; }
};
using Rule = int (Scale::*)(int) const;
template <Rule method> constexpr int call(const Scale& s, int v) {
    return (s.*method)(v);
}
constexpr Rule chosen = &Scale::apply;
constexpr Scale state{7};
static_assert(call<chosen>(state, 5) == 35);
int main() {
    return call<chosen>(state, 6);
}
