#include <utility>
struct Cost {
    int n;
};
constexpr int pick(Cost& x) {
    return 1;
}
constexpr int pick(Cost&& x) {
    return 2;
}
template <class T> constexpr int pass(T&& x) {
    return pick(std::forward<T>(x));
}
constexpr int run() {
    Cost a{3};
    Cost&& b = std::move(a);
    b.n++;
    return a.n * 100 + pass(b) * 10 + pass(std::move(b));
}
static_assert(run() == 412);
int main() {
    return run();
}
