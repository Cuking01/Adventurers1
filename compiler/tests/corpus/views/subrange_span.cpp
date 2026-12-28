#include <algorithm>
#include <array>
#include <ranges>
#include <span>
#include <type_traits>

struct Turn {
    int tick;
    int power;
};

constexpr int apply() {
    std::array<Turn, 5> queue{{{1, 3}, {2, 1}, {2, 3}, {2, 4}, {5, 1}}};
    std::span actions(std::ranges::equal_range(queue, 2, {}, &Turn::tick));
    static_assert(std::is_same_v<decltype(actions), std::span<Turn>>);
    for (auto& turn : actions.first<2>())
        turn.power *= 2;

    auto end = actions.last(0);
    if (!end.empty() || end.data() != queue.data() + 4) return -1;
    auto next = std::ranges::equal_range(queue, 3, {}, &Turn::tick);
    std::span queued(next);
    if (!queued.empty() || queued.data() != end.data()) return -2;
    return 100 * queue[1].power + 10 * queue[2].power + queue[3].power;
}

static_assert(apply() == 264);
int main() {
    std::span<int> empty;
    auto group = std::ranges::equal_range(empty, 1);
    std::span copy(group);
    if (!copy.empty() || copy.data() != empty.data()) return -1;
    return apply();
}
