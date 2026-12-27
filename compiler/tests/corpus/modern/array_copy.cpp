#include <array>
#include <type_traits>
constexpr int dims[]{1, 2, 3};
constexpr auto copied = std::to_array(dims);
static_assert(copied == std::array<int, 3>{1, 2, 3});

int main() {
    int original[]{3, 4};
    auto costs = std::to_array(original);
    static_assert(std::is_same_v<decltype(costs), std::array<int, 2>>);
    costs[1] += 3;
    auto text = std::to_array("ABC");
    if (text.size() != 4 || text[3] != 0 || text[0] != 'A') return -1;
    return costs[1] * 100 + original[1] * 10 + copied[2];
}
