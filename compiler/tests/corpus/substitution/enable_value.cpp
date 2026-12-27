#include <type_traits>
template <class T, std::enable_if_t<std::is_integral_v<T>, int> = 0> int weight(T n) {
    return int(n) * 2;
}
template <class T, std::enable_if_t<std::is_floating_point_v<T>, int> = 0> int weight(T n) {
    return int(n * 5);
}
int main() {
    return weight(3) + weight(2.0);
}
