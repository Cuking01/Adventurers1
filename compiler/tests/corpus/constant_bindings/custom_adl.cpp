#include <tuple>
namespace game {
struct Result {
    int x, y, z;
};
template <std::size_t I> constexpr int& get(Result& r) {
    return I == 0 ? r.z : r.x;
}
template <std::size_t I> constexpr const int& get(const Result& r) {
    return I == 0 ? r.z : r.x;
}
template <std::size_t I> constexpr int get(Result&& r) {
    return (I == 0 ? r.z : r.x) + 10;
}
} // namespace game
namespace std {
template <> struct tuple_size<game::Result> : integral_constant<size_t, 2> {};
template <size_t I> struct tuple_element<I, game::Result> {
    using type = int;
};
} // namespace std
constexpr int test() {
    game::Result r{1, 2, 3};
    auto&& [a, b] = r;
    a += 4;
    const auto& [c, d] = r;
    auto [x, y] = r;
    b = x;
    return a + b * 10 + c * 100 + d * 1000 + x + y;
}
static_assert(test() == 17905);
int main() {
    return test();
}
