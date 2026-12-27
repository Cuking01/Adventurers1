#include <optional>

std::optional<int> lowest(const int* hp, int n) {
    std::optional<int> best;
    for (int i = 0; i < n; ++i) {
        if (hp[i] <= 0) continue;
        if (!best || hp[i] < hp[*best]) best = i;
    }
    return best;
}

int main() {
    int hp[] = {0, 18, 0, 6, 33};
    auto first = lowest(hp, 5);
    if (!first || *first != 3) return -1;
    hp[*first] = 0;
    if (auto next = lowest(hp, 5)) {
        hp[*next] = 0;
        return *first * 100 + *next * 10 + lowest(hp, 4).value_or(9);
    }
    return -2;
}
