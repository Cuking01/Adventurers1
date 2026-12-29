#include <ranges>
#include <map>
int main() {
    std::map<int, int> m{{1, 2}, {3, 5}, {2, 4}};
    for (int& x : m | std::views::values) x *= 2;
    int keys = 0;
    for (auto k : m | std::views::keys) keys = keys * 10 + k;
    return keys + m[3] + m[1];
}
