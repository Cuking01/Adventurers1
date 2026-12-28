#include <vector>
#include <algorithm>
#include <span>

int main() {
    std::vector<int> a{3, 2, 1};
    a.push_back(a.front());
    a.emplace(a.begin() + 1, a.back());
    if (*a.insert(a.begin(), 2, a[2]) != 2) return -1;
    int values[] = {7, 10};
    a.insert(a.end(), values, values + 2);
    a.insert(a.begin() + 2, {8, 9});
    a.erase(a.begin() + 1, a.begin() + 3);
    a.erase(a.begin());
    if (std::erase(a, 3) != 3) return -2;
    if (std::erase_if(a, [](int x){ return x % 2 == 0; }) != 2) return -3;
    std::sort(a.begin(), a.end());
    std::span<int> view(a);
    std::vector<int> b(view.begin(), view.end());
    if (a != b || a < b || !(a <= b)) return -4;
    b.assign(3, 5);
    std::swap(a, b);
    if (a.at(2) != 5 || !(a > b)) return -5;
    int result = 0;
    for (auto i = b.rbegin(); i != b.rend(); ++i) result = result * 10 + *i;
    return result;
}
