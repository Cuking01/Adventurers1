#include <concepts>
template <class T> constexpr int rank(T) {
    return 1;
}
template <class T>
    requires std::integral<T>
constexpr int rank(T) {
    return 2;
}
template <class T>
    requires std::signed_integral<T>
constexpr int rank(T) {
    return 3;
}
template <class T>
    requires std::integral<T>
constexpr int extra(T x)
    requires(sizeof(x) > 0);
template <class U>
    requires std::integral<U>
constexpr int extra(U y)
    requires(sizeof(y) > 0)
{
    return y + 1;
}
struct Player {
    int score;
};
template <class T> int score(T) {
    return -1;
}
template <class T>
int score(T x)
    requires requires { x.score; }
{
    return x.score;
}
template <class T>
    requires false
int score(T x) {
    return T::missing();
}
static_assert(rank(1) == 3 && rank(2u) == 2 && rank(1.5) == 1);
static_assert(extra(2) == 3);
int main() {
    int (*f)(int) = rank;
    return f(4) + rank(1u) * 4 + rank(2.5) * 16 + score(Player{18}) + score(0);
}
