#include <set>
#include <utility>
struct Desc {
    int dir;
    bool operator()(int a, int b) const { return dir * a > dir * b; }
};
int main() {
    int keys[] = {5, 8, 3, 4, 1, 2, 3};
    std::set<int, Desc> a(keys, keys + 7, Desc{1});
    std::set<int, Desc> b(Desc{-1});
    auto largest = a.begin();
    auto second = largest++;
    if (*second != 8 || *largest != 5) return -1;
    a.swap(b);
    if (second != b.begin() || !a.empty() || b.key_comp().dir != 1) return -2;
    a = b;
    b.clear();
    std::set<int, Desc> c(std::move(a));
    if (c.size() != 6) return -3;
    if (!c.erase(4) || c.erase(100)) return -4;
    int result = 0;
    const auto& view = c;
    for (auto it = view.rbegin(); it != view.rend(); ++it) result = result * 10 + *it;
    return result;
}
