#include <algorithm>
#include <iterator>
#include <vector>

struct Entry { int team, id; };
struct Stop { int* last; };
bool operator==(int* p, Stop end) { return p == end.last; }
int main() {
    Entry a[] = {{1, 5}, {1, 8}, {2, 9}, {2, 3}, {1, 7}};
    Entry out[5]{};
    auto r = std::ranges::unique_copy(a, out, {}, &Entry::team);
    if (r.in != a + 5 || r.out != out + 3 || out[0].id != 5 || out[1].id != 9 || out[2].id != 7) return -1;
    int v[] = {1, 2, 2, 3, 1, 1}, b[6]{};
    auto u = std::ranges::unique_copy(v, v + 6, b);
    if (u.in != v + 6 || u.out != b + 4 || b[2] != 3 || b[3] != 1) return -2;
    auto p = std::ranges::rotate_copy(v, v + 3, Stop{v + 6}, b);
    if (p.in != v + 6 || p.out != b + 6 || b[0] != 3 || b[3] != 1 || b[5] != 2) return -3;
    std::vector<int> result;
    auto s = std::ranges::rotate_copy(v, v + 6, std::back_inserter(result));
    if (s.in != v + 6 || !std::ranges::equal(v, result)) return -4;
    auto e = std::ranges::unique_copy(v, v, b);
    return e.in == v && e.out == b ? b[0] + b[1] : -5;
}
