#include <algorithm>
#include <ranges>
#include <vector>
int main() {
    auto pred = [](int n) { return n > 2; };
    auto scale = [](int n) { return n * n; };
    auto values = std::vector<int>{1, 3, 2, 4} | std::views::filter(pred) | std::views::transform(scale);
    int out[2]{};
    auto end = std::ranges::copy(values, out);
    if (end.out != out + 2) return -1;
    return out[0] + out[1];
}
