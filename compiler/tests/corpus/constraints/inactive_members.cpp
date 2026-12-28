#include <concepts>
struct Player {
    int score;
};
template <class T> struct Box {
    T x;
    constexpr int read() const
        requires requires(const T& v) { v.score; }
    {
        return x.score;
    }
    constexpr int read() const
        requires std::integral<T>
    {
        return x;
    }
    int bonus() const
        requires std::integral<T>
    = delete;
    int bonus() const
        requires(!std::integral<T>)
    {
        return 10;
    }
    static constexpr int value(int k)
        requires(sizeof(k) > 0)
    {
        return k;
    }
};
template <class X>
concept Bonus = requires(X& x) { x.bonus(); };
template <class X>
concept Read = requires(X& x) { x.read(); };
static_assert(!Bonus<Box<int>> && Bonus<Box<Player>>);
static_assert(Read<Box<int>> && Read<Box<Player>> && !Read<Box<double>>);
static_assert(Box<int>{7}.read() == 7 && Box<Player>{{9}}.read() == 9);

template <class... T>
constexpr int count(T... args)
    requires(sizeof...(args) > 0)
{
    return sizeof...(T);
}
template <class... T>
constexpr int count(T... args)
    requires(sizeof...(args) == 0)
{
    return 4;
}
int main() {
    Box<Player> x{{3}};
    return x.read() + x.bonus() + x.value(5) + count() + count(1, 2, 3);
}
