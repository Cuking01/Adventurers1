#include <algorithm>
#include <iterator>
#include <numeric>

constexpr int check(int shift) {
    int a[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    auto first = std::make_reverse_iterator(a + 12);
    auto last = std::make_reverse_iterator(a);
    auto cut = std::rotate(first, first + shift, last);
    if (cut != first + (12 - shift)) return -1;
    for (int i = 0; i < 12; ++i)
        if (a[i] != (i + 12 - shift) % 12) return -2;
    return std::gcd(shift, 12 - shift);
}
static_assert(check(0) == 12 && check(12) == 12);
static_assert(check(5) == 1 && check(8) == 4);

int main() {
    int total = 0;
    for (int i = 0; i <= 12; ++i) total += check(i);
    return total;
}
