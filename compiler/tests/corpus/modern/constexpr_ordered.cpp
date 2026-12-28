#include <algorithm>
constexpr int check() {
    int values[] = {1, 1, 2};
    int original[] = {1, 1, 2};
    int other[] = {1, 2, 4};
    int out[6]{};
    auto end = values + 3;
    if (!std::next_permutation(values, end) || values[1] != 2) return -1;
    if (!std::is_permutation(values, end, original, original + 3)) return -2;
    if (!std::prev_permutation(values, end) || values[2] != 2) return -3;
    if (!std::includes(values, end, other, other + 2)) return -4;
    if (std::merge(values, end, other, other + 3, out) != out + 6) return -5;
    if (std::set_union(values, end, other, other + 3, out) != out + 4) return -6;
    if (std::set_intersection(values, end, other, other + 3, out) != out + 2) return -7;
    if (std::set_difference(values, end, other, other + 3, out) != out + 1) return -8;
    if (std::set_symmetric_difference(values, end, other, other + 3, out) != out + 2) return -9;
    return 10 * out[0] + out[1];
}
static_assert(check() == 14);
int main() {
    return check();
}
