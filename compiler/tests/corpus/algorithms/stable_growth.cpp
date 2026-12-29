#include <algorithm>

int values[49];
struct Group {
    bool operator()(int a, int b) const { return a / 100 < b / 100; }
};
int main() {
    for (int i = 0; i < 49; ++i) values[i] = (i * 13 + 7) % 9 * 100 + i;
    std::stable_sort(values, values + 49, Group{});
    int score = 0;
    for (int i = 0; i < 49; ++i) {
        if (i && values[i - 1] >= values[i]) return -1;
        score += (i + 1) * values[i];
    }
    return score;
}
