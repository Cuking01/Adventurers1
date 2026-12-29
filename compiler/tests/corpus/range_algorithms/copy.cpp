#include <algorithm>
struct Count {
    int sum;
    void operator()(int& n) { n += 1; sum += n; }
};
int main() {
    int a[8]{}, b[8]{};
    int c = 0;
    std::generate(a, a + 6, [&] { return c++ / 2; });
    if (std::generate_n(a + 6, 2, [] { return 2; }) != a + 8) return -1;
    if (std::for_each(a, a + 8, Count{0}).sum != 18) return -2;
    if (std::unique_copy(a, a + 8, b) != b + 3) return -3;
    std::replace(a, a + 8, 1, 7);
    std::replace_if(a, a + 8, [](int x) { return x == 2; }, 6);
    std::replace_copy(a, a + 8, b, 3, 5);
    if (b[0] != 7 || b[2] != 6 || b[7] != 5) return -4;
    std::replace_copy_if(b, b + 8, a, [](int x) { return x == 5; }, 1);
    if (std::remove_copy(a, a + 8, b, 1) != b + 4) return -5;
    if (std::remove_copy_if(b, b + 4, a, [](int x) { return x < 7; }) != a + 2) return -6;
    auto p = std::for_each_n(a, 2, [](int& x) { x += 4; });
    if (p != a + 2 || std::for_each_n(p, -1, Count{0}) != p) return -7;
    return a[0] + a[1];
}
