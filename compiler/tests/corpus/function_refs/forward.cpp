#include <utility>
using Fn = int(int);
int plus_one(int n) {
    return n + 1;
}
int twice(int n) {
    return n * 2;
}
int rank(Fn& f) {
    return f(7);
}
int rank(Fn&&) {
    return -42;
}
Fn&& as_rvalue(Fn& f) {
    return f;
}
template <class F> int invoke(F&& f, int n) {
    return std::forward<F>(f)(n);
}
int main() {
    auto& f = plus_one;
    Fn* p = twice;
    Fn& g = *p;
    Fn&& h = g;
    return invoke(f, 3) + invoke(twice, 6) + invoke(*p, 9) + rank(g) + rank(as_rvalue(h)) +
           rank(std::move(h));
}
