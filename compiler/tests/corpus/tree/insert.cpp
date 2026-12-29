#include <map>
#include <unordered_map>
#include <utility>
int main() {
    std::pair<int, int> v{3, 4};
    std::map<int, int> a;
    std::unordered_map<int, int> b;
    if (!a.insert({7, 5}).second || !b.insert({7, 5}).second) return -1;
    if (!a.insert(v).second || !b.insert(v).second) return -2;
    auto& first = *a.begin();
    if (a.insert(first).second || b.insert(first).second) return -3;
    return a[7] + b[3];
}
