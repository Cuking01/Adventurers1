#include <functional>
constexpr int score(int x) {
    return x + 1;
}
constexpr auto p = &score;
constexpr int run(int n) {
    auto f = p;
    auto ref = &f;
    return f(n) + (*ref)(n);
}
static_assert(run(5) == 12);
int main() {
    return std::invoke(p, 5) + run(11);
}
