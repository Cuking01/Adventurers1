#include <type_traits>
struct Choice {
    int value;
    template <class T> explicit(!std::is_integral_v<T>) constexpr Choice(T n) : value(int(n)) {}
};

template <class T> struct Box {
    T value;
    explicit((std::is_same_v<T, int>)) constexpr Box(T v) : value(v) {}
};
static_assert(std::is_convertible_v<int, Choice>);
static_assert(!std::is_convertible_v<double, Choice>);
static_assert(!std::is_convertible_v<int, Box<int>>);
static_assert(std::is_convertible_v<double, Box<double>>);
int main() {
    Box a(7);
    Box b(2.0);
    Choice c = 4;
    Choice d(2.5);
    return a.value * 100 + int(b.value) * 10 + c.value + d.value;
}
