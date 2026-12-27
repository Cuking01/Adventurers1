using Rule = int (*)(int);
template <class T> constexpr T add(T x) {
    return x + 2;
}
constexpr int inc(int x) {
    return x + 1;
}
constexpr Rule chosen = add;
template <auto F> constexpr int visit(int x) {
    return F(x);
}
template <Rule F> constexpr int visit2(int x) {
    return F(x) + 3;
}
static_assert(visit<&inc>(5) == 6);
static_assert(visit2<chosen>(6) == 11);
int main() {
    return visit<chosen>(12) + visit2<inc>(4);
}
