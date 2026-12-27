#include <tuple>
constexpr auto sample = std::make_tuple(4, 6, 8);
constexpr int run(int offset) {
    auto [low, mid, high] = sample;
    auto&& [a, b] = std::make_tuple(low + offset, high - offset);
    a += mid;
    return a * 10 + b;
}
static_assert(run(2) == 126);
int main() {
    return run(1);
}
