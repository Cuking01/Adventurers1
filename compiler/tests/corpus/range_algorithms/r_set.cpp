#include <algorithm>

int main() {
    int a[] = {1, 1, 2, 5, 9, 9, 9};
    int b[] = {1, 2, 2, 6, 9};
    int u[] = {1, 1, 2, 2, 5, 6, 9, 9, 9};
    int i[] = {1, 2, 9};
    int d[] = {1, 5, 9, 9};
    int s[] = {1, 2, 5, 6, 9, 9};
    int out[12]{};
    auto r = std::ranges::set_union(a, b, out);
    if (r.in1 != a + 7 || r.in2 != b + 5 || r.out != out + 9 || !std::equal(out, r.out, u)) return -1;
    auto t = std::ranges::set_intersection(a, b, out);
    if (t.in1 != a + 7 || t.in2 != b + 5 || t.out != out + 3 || !std::equal(out, t.out, i)) return -2;
    auto v = std::ranges::set_difference(a, b, out);
    if (v.in != a + 7 || v.out != out + 4 || !std::equal(out, v.out, d)) return -3;
    auto w = std::ranges::set_symmetric_difference(a, a + 7, b, b + 5, out);
    if (w.in1 != a + 7 || w.in2 != b + 5 || w.out != out + 6 || !std::equal(out, w.out, s)) return -4;
    if (std::ranges::includes(a, b) || std::ranges::includes(b, d)) return -5;
    return std::ranges::includes(a, i) && std::ranges::includes(b, i) && std::ranges::includes(a, d);
}
