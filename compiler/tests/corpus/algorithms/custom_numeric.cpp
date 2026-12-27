#include <numeric>

int main() {
    int digits[] = {2, 5, 7};
    int prefix[3];
    int recovered[3];
    int radix = 10;
    std::partial_sum(digits, digits + 3, prefix, [radix](int n, int digit) {
        return radix * n + digit;
    });
    std::adjacent_difference(prefix, prefix + 3, recovered, [radix](int n, int previous) {
        return n - radix * previous;
    });
    if (prefix[0] != 2 || prefix[1] != 25 || prefix[2] != 257) return -1;
    return recovered[0] * 100 + recovered[1] * 10 + recovered[2];
}
