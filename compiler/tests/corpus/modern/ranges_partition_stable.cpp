#include <algorithm>
#include <functional>
#include <ranges>
#include <span>
struct Order {
    int id;
    bool ready;
};
struct End {
    Order* stop;
};
bool operator==(Order* p, End end) {
    return p == end.stop;
}
int main() {
    Order queue[] = {{2, false}, {1, true}, {4, false}, {3, true}, {5, true}, {6, false}, {7, false}};
    auto waiting = std::ranges::stable_partition(queue, End{queue + 6}, &Order::ready);
    if (waiting.begin() != queue + 3 || waiting.end() != queue + 6 || queue[6].id != 7) return -1;
    if (queue[0].id != 1 || queue[1].id != 3 || queue[2].id != 5) return -2;
    if (queue[3].id != 2 || queue[4].id != 4 || queue[5].id != 6) return -3;
    auto ready = std::ranges::subrange(queue + 0, waiting.begin());
    auto late =
        std::ranges::stable_partition(std::span<Order>(ready), [](int id) { return id < 3; }, &Order::id);
    if (late.size() != 2 || !std::ranges::is_partitioned(queue, std::identity{}, &Order::ready)) return -4;
    return late.front().id * 10 + waiting.back().id;
}
