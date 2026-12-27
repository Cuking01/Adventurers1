#include <numeric>

int main() {
    int costs[] = {2, 3, 4, 5};
    int starts[4]{};
    if (std::exclusive_scan(costs, costs, starts, 5) != starts) return -1;
    if (std::exclusive_scan(costs, costs + 4, starts, 5) != starts + 4) return -2;
    if (starts[0] != 5 || starts[1] != 7 || starts[2] != 10 || starts[3] != 14) return -3;
    if (std::inclusive_scan(costs, costs + 4, costs) != costs + 4) return -4;
    if (costs[0] != 2 || costs[1] != 5 || costs[2] != 9 || costs[3] != 14) return -5;
    auto product = [](int a, int b) { return a * b; };
    if (std::exclusive_scan(costs, costs + 4, costs, 1, product) != costs + 4) return -6;
    if (costs[0] != 1 || costs[1] != 2 || costs[2] != 10 || costs[3] != 90) return -7;
    if (std::inclusive_scan(costs, costs + 4, costs, product, 2) != costs + 4) return -8;
    int total = costs[3];
    if (std::inclusive_scan(costs, costs + 2, costs, product) != costs + 2) return -9;
    return total + costs[1];
}
