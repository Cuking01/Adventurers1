#include <type_traits>
template <class T> std::enable_if_t<std::is_integral_v<T>, int> hit(T n) {
    return n * 2;
}
template <class T> std::enable_if_t<!std::is_integral_v<T>, int> hit(T n) {
    return int(n * 4);
}
template <> int hit<int>(int n) {
    return n * 3;
}
int main() {
    return hit(3) + hit(1.5);
}
