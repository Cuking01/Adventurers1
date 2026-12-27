#include <utility>
int select(int& x) {
    return ++x;
}
int select(int&& x) {
    return 2 * x;
}
int sum(int x, int y, int z) {
    return x * 100 + y * 10 + z;
}
template <class... Ts> int invoke(Ts&&... xs) {
    return sum(select(std::forward<Ts>(xs))...);
}
int main() {
    int a = 2, b = 4;
    int result = invoke(a, 3, b);
    return result + a + b;
}
