#include <algorithm>

int values[63];
int main() {
    // One descent but many inversions. A bounded insertion pass must
    // preserve the permutation and the input order inside equal groups.
    for (int i = 0; i < 63; ++i) values[i] = ((i + 30) % 63) / 3 * 100 + i;
    std::stable_sort(values, values + 63, [](int x, int y) { return x / 100 < y / 100; });
    for (int i = 0; i < 63; ++i)
        if (values[i] != i / 3 * 100 + (i + 33) % 63) return -1;
    return values[0] + values[61];
}
