#include <set>
#include <functional>
#include <type_traits>
int main() {
    std::set<int> s{4, 2, 6, 1, 5, 7, 3};
    static_assert(std::is_same_v<decltype(*s.begin()), const int&>);
    auto dup = s.insert(4);
    if (dup.second || *dup.first != 4 || s.size() != 7) return -1;
    auto kept = s.find(5);
    auto next = s.erase(s.find(4));
    if (next != kept || *kept != 5 || s.count(4) || !s.contains(5)) return -2;
    if (*s.lower_bound(4) != 5 || *s.upper_bound(5) != 6) return -3;
    if (s.lower_bound(8) != s.end() || s.upper_bound(7) != s.end()) return -4;
    auto range = s.equal_range(5);
    if (range.first != kept || *range.second != 6) return -5;
    auto it = s.erase(s.begin(), s.lower_bound(3));
    if (it == s.end() || *it != 3 || *s.rbegin() != 7) return -6;
    int total = 0;
    for (int n : s) total = total * 10 + n;
    return total;
}
