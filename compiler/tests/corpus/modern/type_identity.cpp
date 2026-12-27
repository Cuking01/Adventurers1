#include <type_traits>

using Row = int[3];
static_assert(std::is_bounded_array_v<Row>);
static_assert(!std::is_bounded_array_v<Row[]>);
static_assert(std::is_unbounded_array_v<Row[]>);
static_assert(!std::is_unbounded_array_v<Row>);
static_assert(!std::is_unbounded_array_v<Row&>);
static_assert(std::is_same_v<std::type_identity_t<const int&>, const int&>);
static_assert(std::is_same_v<std::type_identity<Row>::type, Row>);

template <class T> T add(T value, std::type_identity_t<T> delta) {
    return value + delta;
}
int main() {
    double d = 2.5;
    static_assert(std::is_same_v<decltype(add(4, d)), int>);
    return add(4, d);
}
