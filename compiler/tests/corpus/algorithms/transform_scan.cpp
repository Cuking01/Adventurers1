#include <numeric>

struct Order {
    int count;
    int cost;
};

int main() {
    Order orders[] = {{3, 2}, {1, 5}, {2, 7}, {1, 3}};
    auto amount = [](const Order& order) { return order.cost * order.count; };
    auto add = [](int a, int b) { return a + b; };
    int total[4]{};
    if (std::transform_inclusive_scan(orders, orders, total, add, amount) != total) return -1;
    if (std::transform_inclusive_scan(orders, orders + 4, total, add, amount) != total + 4) return -2;
    if (total[0] != 6 || total[1] != 11 || total[2] != 25 || total[3] != 28) return -3;
    if (std::transform_inclusive_scan(orders, orders + 4, total, add, amount, 3) != total + 4) return -4;
    if (total[0] != 9 || total[1] != 14 || total[2] != 28 || total[3] != 31) return -5;
    int factor = 2;
    auto scale = [factor](int x) { return factor * x; };
    if (std::transform_exclusive_scan(total, total + 4, total, 1, add, scale) != total + 4) return -6;
    if (total[0] != 1 || total[1] != 19 || total[2] != 47 || total[3] != 103) return -7;
    return total[3];
}
