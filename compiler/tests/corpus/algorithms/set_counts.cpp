#include <algorithm>

int main() {
    int a[] = {1, 1, 1, 4, 5};
    int b[] = {1, 2, 2, 4, 4};
    int out[10]{};
    int both[] = {1, 4};
    int all[] = {1, 1, 1, 2, 2, 4, 4, 5};
    int left[] = {1, 1, 5};
    int one[] = {1, 1, 2, 2, 4, 5};
    if (!std::includes(a, a + 5, both, both + 2)) return -1;
    if (std::includes(b, b + 5, a, a + 2)) return -2;
    if (!std::includes(b, b, a, a)) return -3;
    auto end = std::set_union(a, a + 5, b, b + 5, out);
    if (!std::equal(out, end, all, all + 8)) return -4;
    end = std::set_intersection(a, a + 5, b, b + 5, out);
    if (!std::equal(out, end, both, both + 2)) return -5;
    end = std::set_difference(a, a + 5, b, b + 5, out);
    if (!std::equal(out, end, left, left + 3)) return -6;
    end = std::set_symmetric_difference(a, a + 5, b, b + 5, out);
    if (!std::equal(out, end, one, one + 6)) return -7;
    if (std::set_difference(a, a, b, b + 5, out) != out) return -8;
    if (std::set_intersection(a, a + 5, b, b, out) != out) return -9;
    end = std::merge(a, a + 5, b, b + 5, out);
    if (end != out + 10 || !std::is_sorted(out, end)) return -10;
    return out[2] * 100 + out[4] * 10 + out[8];
}
