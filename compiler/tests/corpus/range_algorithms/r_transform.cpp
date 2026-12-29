#include <algorithm>
#include <functional>
#include <iterator>
#include <vector>
struct Slot { int score; };
int main() {
    Slot a[] = {{5}, {7}, {9}}, b[] = {{1}, {2}};
    int values[3]{};
    auto twice = [](int v) { return v * 2; };
    auto u = std::ranges::transform(a, values, twice, &Slot::score);
    if (u.in != a + 3 || u.out != values + 3 || values[2] != 18) return -1;
    std::vector<int> out;
    auto add = std::plus<int>{};
    auto v = std::ranges::transform(a, b, std::back_inserter(out), add, &Slot::score, &Slot::score);
    if (v.in1 != a + 2 || v.in2 != b + 2 || out[1] != 9) return -2;
    auto w = std::ranges::transform(values, values + 3, values, twice);
    if (w.in != values + 3 || values[1] != 28) return -3;
    int diff[3]{};
    auto z = std::ranges::transform(values, values + 3, out.begin(), out.end(), diff, std::minus<int>{});
    if (z.out != diff + 2 || z.in1 != values + 2 || z.in2 != out.end()) return -4;
    return diff[0] + diff[1];
}
