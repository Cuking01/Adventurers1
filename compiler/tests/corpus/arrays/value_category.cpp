#include <utility>
template <class T, unsigned N> constexpr int pick(T (&a)[N]) {
    return a[0] + int(N);
}
template <class T, unsigned N> constexpr int pick(T (&&a)[N]) {
    return a[0] - int(N);
}
constexpr int run() {
    int a[] = {7, 2};
    return 10 * pick(a) + pick(std::move(a));
}
static_assert(run() == 95);
int main() {
    return run();
}
