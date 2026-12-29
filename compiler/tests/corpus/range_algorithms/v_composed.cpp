#include <ranges>
#include <algorithm>
int main() {
    auto evens = std::views::filter([](int n) { return n % 2 == 0; });
    auto selected = evens | std::views::transform([](int n) { return n + 2; }) | std::views::take(2);
    int a[] = {1, 2, 4, 8};
    int b[] = {5, 6};
    int sum = 0;
    for (int v : a | selected) sum += v;
    for (int v : b | selected) sum += v;
    return sum;
}
