#include <algorithm>
#include <ranges>
#include <type_traits>

int main() {
    int values[] = {1, 2, 3, 4, 9, 1};
    auto low = [](int x) { return x < 3; };
    auto window = std::views::drop_while(low) | std::views::take_while([](int x) { return x < 8; });
    auto prefix = values | window;
    static_assert(!std::ranges::borrowed_range<decltype(prefix)>);
    int sum = 0;
    for (int n : prefix) sum += n;
    if (sum != 7) return -1;
    auto after = std::ranges::find(values | std::views::drop_while(low), 4);
    if (after != values + 3) return -2;
    const auto first = std::views::take_while(values, low);
    if (std::ranges::distance(first) != 2) return -3;
    auto sequence = std::views::iota(0) | std::views::drop_while([](int x) { return x < 5; })
        | std::views::take_while([](int x) { return x < 10; });
    for (int n : sequence) sum += n;
    return sum;
}
