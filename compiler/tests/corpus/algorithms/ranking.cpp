#include <algorithm>
#include <array>
#include <iterator>

struct Candidate {
    int distance;
    int slot;
};

int main() {
    std::array<Candidate, 5> targets{{{6, 1}, {8, 2}, {3, 3}, {8, 4}, {7, 5}}};
    int goal = 7;
    auto closer = [goal](const auto& a, const auto& b) {
        int x = a.distance - goal;
        int y = b.distance - goal;
        return x * x < y * y;
    };
    std::stable_sort(std::begin(targets), std::end(targets), closer);
    if (targets[4].slot != 3) return -1;
    int order = 0;
    for (int i = 0; i < 4; ++i) order = order * 10 + targets[i].slot;
    return order;
}
