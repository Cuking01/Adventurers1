#include <type_traits>
template <class T, class = void> struct Multiple : std::false_type {};
template <class T> struct Multiple<T, std::enable_if_t<(sizeof(T) > 1)>> : std::true_type {};

template <class T, class = std::enable_if_t<(sizeof(T) < 2)>> int small(int) {
    return 2;
}
template <class T> int small(double) {
    return 1;
}
template <class T, std::enable_if_t<(sizeof(T) > 1), int> = 0> int large(int) {
    return 5;
}
template <class T> int large(double) {
    return 1;
}
template <class T> std::enable_if_t<((sizeof(T) >> 1) != 0), int> shifted(int) {
    return 4;
}
template <class T> int shifted(double) {
    return 1;
}
using Row = char[2];
static_assert(Multiple<Row>::value && !Multiple<char>::value);
int main() {
    return small<char>(1) + small<Row>(1) + large<char>(1) + large<Row>(1) + shifted<Row>(1) +
           shifted<char>(1);
}
