#include <array>
#include <functional>
#include <numeric>
#include <type_traits>

struct Target {
    int hp;
    int guard;
};

int main() {
    const std::array<int, 5> weights{2, 4, 1, 5, 3};
    int damage[] = {8, 3, 2, 7, 4};
    const Target team[] = {{12, 1}, {0, 0}, {10, 3}, {5, 5}, {3, 2}};

    if (std::reduce(weights.begin(), weights.end()) != 15) return -1;
    if (std::reduce(damage, damage + 5, 9) != 33) return -2;
    auto flags = std::reduce(weights.rbegin(), weights.rend(), 8, [](int a, int b) { return a | b; });
    if (flags != 15) return -3;
    auto weighted = std::transform_reduce(damage, damage + 5, weights.begin(), 0);
    if (weighted != 77) return -4;

    auto total = std::transform_reduce(team, team + 5, 1, std::plus<>{},
                                       [](const Target& t) { return t.hp + t.guard; });
    auto gain =
        std::transform_reduce(team, team + 5, damage, 0, std::plus<>{}, [](const Target& t, int amount) {
            if (t.hp == 0 || amount <= t.guard) return 0;
            return amount - t.guard;
        });
    auto score = std::reduce(weights.begin(), weights.end(), 0.5);
    static_assert(std::is_same_v<decltype(score), double>);
    if (score != 15.5) return -5;
    return total * 100 + gain;
}
