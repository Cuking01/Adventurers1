#include <type_traits>

template <class T>
constexpr auto weight(const T& x, int) -> std::enable_if_t<std::is_same_v<decltype(x.get()), int>, int> {
    return x.get();
}
template <class T> constexpr int weight(const T&, double) {
    return 1;
}

struct Cost {
    constexpr int get() const { return 7; }
};
struct Percent {
    constexpr double get() const { return 4.0; }
};
struct Other {};
static_assert(weight(Cost{}, 1) == 7 && weight(Percent{}, 1) == 1);
int main() {
    return weight(Cost{}, 1) + weight(Other{}, 1) + weight(3, 1);
}
