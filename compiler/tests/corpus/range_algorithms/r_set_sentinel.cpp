#include <algorithm>
#include <ranges>
#include <iterator>
#include <vector>

struct Stop { int* last; };
bool operator==(int* i, Stop s) { return i == s.last; }

int main() {
    int a[] = {4, 8, 8, 12, 14};
    int b[] = {1, 2, 4};
    int out[10]{};
    auto i = std::ranges::set_intersection(a, Stop{a + 5}, b, Stop{b + 3}, out);
    if (i.in1 != a + 5 || i.in2 != b + 3 || i.out != out + 1 || out[0] != 4) return -1;
    auto empty = std::ranges::set_intersection(b, Stop{b}, a, Stop{a + 5}, out);
    if (empty.in1 != b || empty.in2 != a + 5 || empty.out != out) return -2;
    std::vector<int> combined;
    auto full = std::ranges::merge(a, Stop{a + 5}, b, Stop{b + 3}, std::back_inserter(combined));
    if (full.in1 != a + 5 || full.in2 != b + 3 || combined.size() != 8) return -3;
    if (!std::ranges::includes(combined, a) || !std::ranges::includes(combined, b)) return -4;
    auto d = std::ranges::set_difference(combined, a, out);
    if (d.out != out + 3 || !std::equal(out, d.out, b)) return -5;
    auto v = std::ranges::set_symmetric_difference(a, Stop{a}, b, Stop{b + 3}, out);
    return v.in1 == a && v.in2 == b + 3 && v.out == out + 3 ? out[0] + out[2] : -6;
}
