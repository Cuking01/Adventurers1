#include <ranges>

int table[32];
int phase;
void init() {
    for (int i = 0; i < 32; ++i) table[i] = i;
}

int decide(int lower) {
    auto high = table | std::views::filter([lower](int v) { return v > lower; });
    int count = phase++ ? 8 : 1;
    int sum = 0;
    for (int i = 0; i < count; ++i) sum += *high.begin();
    return sum;
}
