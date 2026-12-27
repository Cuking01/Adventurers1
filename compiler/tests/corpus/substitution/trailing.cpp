#include <type_traits>
template <class T> auto score(T x) -> std::enable_if_t<std::is_integral_v<T>, int> {
    return x + 4;
}
int score(double n) {
    return int(10 * n);
}
int main() {
    return score(2) + score(1.25);
}
