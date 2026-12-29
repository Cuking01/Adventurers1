#include <algorithm>
int main() {
    int a[] = {2, 3, 4, 5, 6};
    if (std::shift_left(a, a + 5, 2) != a + 3) return -1;
    if (a[0] != 4 || a[1] != 5 || a[2] != 6) return -2;
    if (std::shift_right(a, a + 5, 2) != a + 2) return -3;
    if (std::shift_left(a, a + 5, 0) != a + 5) return -4;
    if (std::shift_right(a, a + 5, 0) != a) return -5;
    if (std::shift_right(a, a + 5, 10) != a + 5) return -6;
    if (std::shift_left(a, a + 5, 10) != a) return -7;
    return a[2] + a[3] + a[4];
}
