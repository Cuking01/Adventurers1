#include <type_traits>

template<class T> struct Factory {
    template<class... Args, class U = T, class = std::enable_if_t<std::is_constructible_v<U, Args...>>>
    static constexpr int test(Args... args) { return U(args...).score; }
    static constexpr int test(int) { return 3; }
};
struct Sum {
    int score;
    constexpr Sum(int a, int b) : score(a + b) {}
};
static_assert(Factory<Sum>::test(1) == 3 && Factory<Sum>::test(7, 8) == 15);

template<class... T, std::enable_if_t<(sizeof...(T) == 0), int> = 0>
constexpr int score(T...) { return 2; }
template<class... T, std::enable_if_t<(sizeof...(T) > 0), int> = 0>
constexpr int score(T... x) { return (x + ...); }

static_assert(score() == 2 && score(5, 9) == 14);
int main() {
    return Factory<Sum>::test(7, 19) + score() + score(5, 9);
}
