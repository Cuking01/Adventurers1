#include <tuple>
struct Duo {
    int& first;
    int hidden;
    int& second;
    template <std::size_t I> constexpr int& get() const { return I == 0 ? second : first; }
};
namespace std {
template <> struct tuple_size<Duo> : integral_constant<size_t, 2> {};
template <size_t I> struct tuple_element<I, Duo> {
    using type = int&;
};
} // namespace std
constexpr int test() {
    int x = 1, y = 2;
    const auto [b, a] = Duo{x, 5, y};
    static_assert(std::is_same_v<decltype(b), int&>);
    b = 4;
    a += 2;
    return x * 10 + y;
}
static_assert(test() == 34);
int main() {
    return test();
}
