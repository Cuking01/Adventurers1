template <class T> struct Op {
    T apply;
};
template <class T> constexpr T adjust(T n) {
    return n * 2;
}
template <int N> constexpr int inc(int n) {
    return n + N;
}
using Rule = int (*)(int);
struct Set {
    Op<Rule> first, second;
};
constexpr Set fixed{{adjust}, {&inc<3>}};
static_assert(fixed.first.apply(fixed.second.apply(5)) == 16);
int main() {
    Set runtime{{&inc<5>}, {&adjust}};
    return runtime.first.apply(runtime.second.apply(fixed.first.apply(3)));
}
