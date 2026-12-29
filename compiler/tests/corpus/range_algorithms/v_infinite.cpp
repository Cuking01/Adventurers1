#include <ranges>
#include <algorithm>
int main() {
    auto a = std::views::iota(5) | std::views::drop(2) | std::views::take(4);
    int sum = 0;
    for (int v : a) sum += v;
    auto odd = [](int v) { return (v & 1) != 0; };
    auto b = std::views::iota(1) | std::views::filter(odd) | std::views::take(4);
    int out[4]{};
    auto result = std::ranges::copy(b, out);
    if (result.out != out + 4 || out[3] != 7) return -1;
    return sum + out[1];
}
