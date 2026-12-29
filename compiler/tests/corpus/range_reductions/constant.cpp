#include <algorithm>
#include <functional>
#include <numeric>

constexpr int total() {
    int values[4]{};
    std::ranges::iota(values, 2);
    return std::ranges::fold_left(values, 28, std::plus<int>{});
}
static_assert(total() == 42);

int main() {
    return total();
}
