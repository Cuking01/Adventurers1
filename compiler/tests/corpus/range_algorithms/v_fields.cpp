#include <algorithm>
#include <ranges>
struct Item { int hp; };
int main() {
    Item a[] = {{1}, {4}, {2}};
    auto values = std::views::transform(a, &Item::hp);
    values[0] = 7;
    std::ranges::sort(values);
    const auto& view = values;
    return view[0] * 100 + view[1] * 10 + view[2];
}
