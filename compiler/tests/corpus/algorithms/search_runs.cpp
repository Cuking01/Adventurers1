#include <algorithm>

int main() {
    int actions[] = {7, 7, 1, 7, 1, 7, 7, 7, 7};
    auto end = actions + 9;
    if (std::adjacent_find(end, end) != end || std::adjacent_find(end - 1, end) != end) return -1;
    if (std::adjacent_find(actions + 1, end) != actions + 5) return -2;
    if (std::search_n(actions, end, 0, 1) != actions) return -3;
    if (std::search_n(actions, end, -2, 1) != actions) return -4;
    if (std::search_n(actions, end, 1, 1) != actions + 2) return -5;
    if (std::search_n(actions, end, 5, 7) != end) return -6;
    if (std::search_n(end, end, 1, 7) != end) return -7;
    int limit = 6;
    auto streak =
        std::search_n(actions, end, 4u, limit, [](int action, int threshold) { return action >= threshold; });
    if (streak != actions + 5) return -8;
    return streak - actions;
}
