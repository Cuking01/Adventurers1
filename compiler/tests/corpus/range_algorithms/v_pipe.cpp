#include <ranges>
#include <vector>
int main() {
    std::vector<int> a{2, 4};
    auto b = a | std::views::all;
    auto c = b | std::views::all;
    c.front() = 8;
    int m[] = {3, 9};
    auto n = m | std::views::all;
    return a.front() + n[1];
}
