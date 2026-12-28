#include <concepts>
namespace league {
template <class T> struct Rank {
    T score;
    constexpr Rank(T x) : score(x) {}
};
template <class T>
    requires std::integral<T>
Rank(T) -> Rank<double>;
template <std::signed_integral T> Rank(T) -> Rank<int>;
template <std::integral T> struct Box {
    T score;
    constexpr Box(T x) : score(x) {}
};
} // namespace league
int main() {
    auto a = league::Rank(8);
    auto b = league::Rank(2u);
    auto c = league::Rank(3.5);
    auto d = league::Box(4u);
    static_assert(std::same_as<decltype(a), league::Rank<int>>);
    static_assert(std::same_as<decltype(b), league::Rank<double>>);
    static_assert(std::same_as<decltype(c), league::Rank<double>>);
    static_assert(std::same_as<decltype(d), league::Box<unsigned>>);
    return a.score + int(b.score + c.score) + int(d.score);
}
