#include <numeric>

int append(int prefix, int digit) { return prefix * 10 + digit; }
int gap(int first, int second) { return second - first; }

int main() {
    int a[] = {1, 2, 3};
    int b[] = {7, 4, 11};
    double weights[] = {0.5, 1.5, 2.5};
    if (std::inner_product(a, a, b, 17) != 17) return -1;
    int dot = std::inner_product(a, a + 3, b, 1);
    int gaps = std::inner_product(a, a + 3, b, 0, append, gap);
    double weighted = std::inner_product(a, a + 3, weights, 0.25);
    return dot * 100 + gaps + static_cast<int>(weighted * 4);
}
