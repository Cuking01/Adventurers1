#include <type_traits>
template <class T> std::enable_if_t<std::is_integral_v<T>, int> score(T t) {
    return int(t) * 2;
}
template <class T> std::enable_if_t<!std::is_integral_v<T>, int> score(T t) {
    return int(t * 10);
}
int main() {
    return score(3) + score(2.5) + score(1) + score(0.5);
}
