#include <unordered_set>
#include <utility>
int main() {
    std::unordered_set<int> a{7, 1, 3, 7, 5, 11};
    std::unordered_set<int> b{20, 24};
    auto it = a.find(7);
    a.swap(b);
    if (it != b.find(7) || !a.contains(24) || b.size() != 5) return -1;
    b.erase(it);
    if (b.contains(7) || !b.insert(8).second || b.insert(5).second) return -2;
    auto copy = b;
    if (copy != b) return -3;
    a = std::move(b);
    if (a != copy) return -4;
    auto n = std::erase_if(a, [](int x) { return x > 5; });
    if (n != 2 || a.size() != 3) return -5;
    a.erase(a.begin(), a.end());
    if (!a.empty()) return -6;
    a = copy;
    const auto& view = a;
    int sum = 0;
    for (int x : view) sum += x;
    return sum;
}
