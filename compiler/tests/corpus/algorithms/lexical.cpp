#include <algorithm>

struct Priority {
    int score;
};
struct Better {
    bool operator()(Priority p, int n) const { return p.score > n; }
    bool operator()(int n, Priority p) const { return n > p.score; }
};

int main() {
    const int a[] = {3, 1, 6};
    const int b[] = {3, 1, 7};
    if (!std::lexicographical_compare(a, a + 3, b, b + 3)) return -1;
    if (std::lexicographical_compare(b, b + 3, a, a + 3)) return -2;
    if (std::lexicographical_compare(a, a + 2, b, b + 2)) return -3;
    if (!std::lexicographical_compare(a, a + 2, b, b + 3)) return -4;
    if (!std::lexicographical_compare(a, a, a, a + 1)) return -5;
    const Priority p[] = {{3}, {1}, {7}};
    if (std::lexicographical_compare(b, b + 3, p, p + 3, Better{})) return -6;
    return std::lexicographical_compare(p, p + 3, a, a + 3, Better{});
}
