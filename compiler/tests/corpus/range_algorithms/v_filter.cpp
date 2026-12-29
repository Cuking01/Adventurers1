#include <ranges>
int main() {
    int a[] = {1, 2, 3, 4, 5};
    auto odd = a | std::views::filter([](int n) { return n & 1; });
    for (int& n : odd) n += 2;
    if (a[4] != 7 || *--odd.end() != 7) return -1;
    auto scaled = odd | std::views::transform([](int n) { return n + 2; });
    int sum = 0;
    for (int x : scaled) sum += x;
    return sum;
}
