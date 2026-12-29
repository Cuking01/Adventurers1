template<class R, class... A>
constexpr unsigned arity(R (*p)(A...)) {
    return sizeof...(A);
}
template<class R, class... A>
constexpr unsigned fixed(R (*p)(int, A...)) {
    return sizeof...(A);
}
template<class R, class P>
constexpr R apply(R (*call)(P), P x) {
    return call(x);
}
constexpr int value() { return 3; }
constexpr int inc(int x) { return x + 1; }
constexpr unsigned pair(int x, const int& y) { return x + y; }
static_assert(arity(value) == 0);
static_assert(arity(&pair) == 2);
static_assert(fixed(&pair) == 1);
static_assert(apply(inc, 41) == 42);
int main() {
    return apply(&inc, 41);
}
