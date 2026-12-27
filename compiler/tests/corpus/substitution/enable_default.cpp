#include <type_traits>
template <class T, class = std::enable_if_t<std::is_integral_v<T>>> int hit(T n) {
    return int(n) * 2;
}
int hit(double n) {
    return int(n * 4);
}
int main() {
    return hit(3) + hit(1.5);
}
