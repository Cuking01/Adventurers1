#include <algorithm>
#include <array>
#include <numeric>

struct Twice {
    constexpr int operator()(int x) const { return 2 * x; }
};

constexpr int run() {
    std::array<int, 4> source{}, dest{};
    std::iota(source.begin(), source.end(), 1);
    auto finish = std::transform(source.begin(), source.end(), dest.begin(), Twice{});
    return std::accumulate(dest.begin(), finish, 0);
}
static_assert(run() == 20);
int main() {
    return run();
}
