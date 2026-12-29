#include <algorithm>

int values[67];
int main() {
    for (int i = 0; i < 67; ++i) values[i] = (i * 31 + 8) % 67;
    std::sort(values, values + 67);
    for (int i = 0; i < 67; ++i)
        if (values[i] != i) return -1;
    std::sort(values, values + 67, [](int x, int y) { return x > y; });
    for (int i = 0; i < 67; ++i)
        if (values[i] != 66 - i) return -2;
    std::swap(values[1], values[65]);
    std::sort(values, values + 67, [](int x, int y) { return x > y; });
    return values[1] - values[65];
}
