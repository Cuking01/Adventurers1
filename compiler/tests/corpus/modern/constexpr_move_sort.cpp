#include <algorithm>
#include <array>
struct Less {
    constexpr bool operator()(int x, int y) const { return x < y; }
};
constexpr int score() {
    std::array<int, 4> a{3, 2, 4, 1};
    std::sort(a.begin(), a.end(), Less{});
    return a[0] * 1000 + a[1] * 100 + a[2] * 10 + a[3];
}
static_assert(score() == 1234);
int main() {
    return score();
}
