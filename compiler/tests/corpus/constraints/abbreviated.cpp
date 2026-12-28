#include <concepts>
template <class T>
concept Ready = requires(T x) {
    { x.score } -> std::same_as<int&>;
};
struct Player {
    int score;
};
constexpr int score(auto x) {
    return -1;
}
constexpr int score(std::integral auto x) {
    return x + 1;
}
constexpr int score(Ready auto x) {
    return x.score;
}
constexpr auto add(std::integral auto x, std::same_as<int> auto y) {
    return x + y;
}
constexpr auto plus(const std::integral auto& x)
    requires(sizeof(x) > 0)
{
    return x + 1;
}
int main() {
    Player p{4};
    return score(1) + score(p) + score(3.5) + add(3, 5) + plus(5);
}
