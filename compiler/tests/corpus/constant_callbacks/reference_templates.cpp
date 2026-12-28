#include <type_traits>
using Op = int(int);
constexpr int inc(int x) {
    return x + 1;
}
constexpr int times3(int x) {
    return x * 3;
}
template <class F> constexpr int apply(F&& f, int n) {
    static_assert(std::is_same_v<F, Op&>);
    return f(n) + f(f(n));
}
template <class F> constexpr int copied(F f, int n) {
    static_assert(std::is_same_v<F, Op*>);
    return f(n);
}
template <class F> constexpr F& forward_op(F& f) {
    return f;
}
static_assert(copied(inc, 1) == 2);
static_assert(apply(inc, 2) == 7);
static_assert(apply(forward_op(times3), 2) == 24);
int main() {
    return copied(inc, 4) + apply(times3, 2);
}
