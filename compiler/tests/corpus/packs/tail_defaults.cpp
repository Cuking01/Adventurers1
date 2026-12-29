#include <type_traits>
#include <utility>
struct Score {
    int n;
    constexpr Score(int a, int b) : n(a * b) {}
};

template<class T, class... A, class U = std::decay_t<T>,
         std::enable_if_t<std::is_constructible_v<U, A...>, int> = 0>
constexpr U construct(A&&... args) {
    return U(static_cast<A&&>(args)...);
}

template<class... A, class R = int, R Bias = 3>
constexpr R combine(A... args) { return (args + ... + Bias); }

template<class... A, std::enable_if_t<(sizeof...(A) > 1), int> = 0>
constexpr int pick(A... args) { return (args + ...); }
constexpr int pick(int) { return 1; }

static_assert(combine() == 3 && combine(1, 2) == 6);
static_assert(construct<const Score&>(3, 5).n == 15);
static_assert(pick(6) == 1 && pick(5, 6) == 11);
int main() {
    auto result = construct<Score, int, int>(3, 8);
    return result.n + combine(2, 3) + pick(4, 6);
}
