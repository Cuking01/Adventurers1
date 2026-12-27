#include <algorithm>

struct Order {
    int target;
    int priority;
};

int main() {
    int ids[] = {4, -1, 4, 2, 2, 2, -1, 4, 4};
    if (std::remove(ids, ids, -1) != ids || std::unique(ids, ids) != ids) return -1;
    auto end = std::remove(ids, ids + 9, -1);
    if (end != ids + 7) return -2;
    end = std::unique(ids, end);
    if (end != ids + 3 || ids[0] != 4 || ids[1] != 2 || ids[2] != 4) return -3;
    if (std::remove(ids, end, 5) != end || std::unique(ids, end) != end) return -4;

    Order orders[] = {{3, 5}, {3, 6}, {2, 1}, {3, 7}, {1, 8}, {1, 4}};
    int minimum = 3;
    auto active =
        std::remove_if(orders, orders + 6, [minimum](const Order& x) { return x.priority < minimum; });
    if (active != orders + 5) return -5;
    active = std::unique(orders, active, [](const auto& a, const auto& b) { return a.target == b.target; });
    if (active != orders + 2 || orders[0].target != 3 || orders[1].target != 1) return -6;
    int result = 10 * orders[0].priority + orders[1].priority;
    if (std::remove_if(orders, active, [](const Order&) { return true; }) != orders) return -7;
    return result;
}
