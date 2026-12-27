#include <algorithm>
#include <array>
#include <tuple>

constexpr int median(int a, int b, int c) {
    std::array weights{a, b, c};
    std::sort(weights.begin(), weights.end(), [](int x, int y) { return x < y; });
    return weights[1];
}
constexpr int bonus = median(7, 2, 5);
static_assert(bonus == 5);

struct Life {
    int hp;
};
struct Cast {
    int charge;
};

template <class... Parts> struct Unit : Parts... {
    Unit(Parts... parts) : Parts(parts)... {}
};
using Enemy = Unit<Life, Cast>;

int interrupt(const Enemy& enemy) {
    return 2 * enemy.charge;
}
int finish(const Enemy& enemy) {
    return 10 + bonus - enemy.hp;
}

using Rate = int(const Enemy&);
Rate& policy(int turn) {
    return turn % 2 ? finish : interrupt;
}

int readyAt[4]{};
int turn = 0;

int decide(int x) {
    // Slots 2 and 3 tie for the highest charge. Preserve their order and
    // skip the winner for two more decisions, even if the policy changes.
    Enemy targets[] = {
        {Life{x + 3}, Cast{4}}, {Life{x}, Cast{9}}, {Life{x - 1}, Cast{9}}, {Life{x - 2}, Cast{7}}};
    Rate& rate = policy(turn);
    std::array order{0, 1, 2, 3};
    std::array<int, 4> scores{};
    for (int i : order)
        scores[i] = rate(targets[i]);
    std::stable_sort(order.begin(), order.end(), [&scores](int a, int b) { return scores[a] > scores[b]; });
    auto chosen = std::find_if(order.begin(), order.end(), [](int i) { return readyAt[i] <= turn; });
    if (chosen == order.end()) return -1;
    const auto [slot, score] = std::tuple{*chosen, scores[*chosen]};
    readyAt[slot] = turn + 3;
    ++turn;
    return (slot + 1) * 1000 + score * 10 + turn;
}
