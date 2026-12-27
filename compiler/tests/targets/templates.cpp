#include <expected>
#include <optional>
#include <utility>

struct Score {
    int value;
    template <class... Part> explicit Score(int weight, Part... parts) : value(weight * (0 + ... + parts)) {}
};

template <class T, std::size_t... I>
std::expected<int, int> choose(const T& scores, std::index_sequence<I...>) {
    std::optional<int> best;
    auto consider = [&best]<class U>(const U& x) {
        if (x.value > 0 && (!best || x.value > *best)) best.emplace(x.value);
    };
    (consider(scores[I]), ...);
    if (!best) return std::unexpected<int>(-1);
    return *best;
}

int tick = 0;
int decide(int n) {
    int bonus = ++tick;
    Score scores[] = {Score{1, n, -2 * bonus}, Score{2, n, -3 * bonus}, Score{3, n, -4 * bonus}};
    auto result = choose(scores, std::make_index_sequence<3>{});
    return result ? *result : result.error();
}
