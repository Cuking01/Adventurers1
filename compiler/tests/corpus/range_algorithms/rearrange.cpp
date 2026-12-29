#include <algorithm>
int main() {
    int a[] = {1, 2, 3, 4, 5, 6};
    int b[6]{};
    if (std::copy_backward(a, a + 4, a + 6) != a + 2) return -1;
    std::iter_swap(a, a + 1);
    if (std::reverse_copy(a, a + 6, b) != b + 6) return -2;
    if (b[0] != 4 || b[4] != 1 || b[5] != 2) return -3;
    if (std::rotate_copy(b, b + 2, b + 6, a) != a + 6) return -4;
    if (a[0] != 2 || a[4] != 4 || a[5] != 3) return -5;
    if (std::move_backward(a, a + 5, a + 6) != a + 1) return -6;
    if (std::move(a + 1, a + 6, b) != b + 5) return -7;
    return 10 * b[0] + b[4];
}
