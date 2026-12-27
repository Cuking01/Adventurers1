#include <algorithm>
#include <array>
#include <numeric>

constexpr std::array<int, 0> empty{};
static_assert(empty.begin() == empty.end());
static_assert(std::accumulate(empty.begin(), empty.end(), 3) == 3);
static_assert(std::find(empty.begin(), empty.end(), 0) == empty.end());
int main() {
    return std::accumulate(empty.begin(), empty.end(), 42);
}
