#include <algorithm>

struct Priority {
    bool operator()(int a, int b) const { return a / 100 < b / 100; }
};
int values[39];

int main() {
    for (int i = 0; i < 39; ++i) values[i] = i * 100;
    std::swap(values[0], values[38]);
    std::stable_sort(values, values + 39, Priority{});
    for (int i = 0; i < 39; ++i)
        if (values[i] != i * 100) return -1;
    // The displaced 1 and 10 must stay in input order with their peers.
    // Swapping them back directly would cross equivalent elements.
    for (int i = 0; i < 39; ++i) values[i] = i / 3 * 100;
    std::swap(values[3], values[32]);
    for (int i = 0; i < 39; ++i) values[i] += i;
    std::stable_sort(values, values + 39, Priority{});
    for (int i = 0; i < 39; ++i) {
        if (values[i] / 100 != i / 3) return -2;
        if (i && values[i] <= values[i - 1]) return -3;
    }
    return values[5] + values[30];
}
