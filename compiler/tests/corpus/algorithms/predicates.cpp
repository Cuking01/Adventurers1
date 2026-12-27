#include <algorithm>

int main() {
    int levels[] = {2, 3, 4, 7};
    int limit = 4;
    auto ready = [&limit](int x) { return x >= limit; };
    if (!std::any_of(levels, levels + 4, ready) || std::all_of(levels, levels + 4, ready)) return -1;
    if (std::none_of(levels, levels + 4, ready)) return -2;
    if (std::any_of(levels, levels, ready) || !std::all_of(levels, levels, ready) ||
        !std::none_of(levels, levels, ready)) return -3;
    limit = 8;
    if (!std::none_of(levels, levels + 4, ready)) return -4;
    limit = 2;
    return std::all_of(levels, levels + 4, ready) ? 1 : 0;
}
