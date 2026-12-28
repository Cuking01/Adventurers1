#include <concepts>
namespace policy {
template <class T>
concept HasScore = requires(const T& x) {
    { x.score() } -> std::integral;
};
template <class T>
concept Mutable = HasScore<T> && requires(T& x) {
    { x.value } -> std::same_as<int&>;
    { x.value = 3 } -> std::same_as<int&>;
};
template <class T> constexpr int read(const T& t) {
    if constexpr (HasScore<T>)
        return t.score();
    else
        return -1;
}
} // namespace policy
struct Good {
    int value;
    constexpr int score() const { return value; }
};
struct Floating {
    double score() const;
};
struct Action {
    int operator()(int, int) const;
};
static_assert(policy::Mutable<Good> && !policy::Mutable<const Good>);
static_assert(!policy::HasScore<int> && !policy::HasScore<Floating>);
static_assert(std::invocable<Action, int, int> && !std::invocable<Action>);
static_assert(std::regular_invocable<Action, int, int>);
static_assert(std::floating_point<const double> && std::signed_integral<int>);
static_assert(std::unsigned_integral<unsigned> && !std::unsigned_integral<int>);
static_assert(!std::integral<int&> && std::same_as<decltype(std::integral<int>), bool>);
int main() {
    return policy::read(Good{42}) - policy::read(Floating{});
}
