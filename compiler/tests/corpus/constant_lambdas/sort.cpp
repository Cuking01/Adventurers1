#include <algorithm>
#include <array>
constexpr int order() {
    std::array<int, 5> speed{7, 3, 1, 6, 9};
    std::sort(speed.begin(), speed.end(), [](int a, int b) { return a > b; });
    return 100 * speed[0] + 10 * speed[1] + speed[4];
}
static_assert(order() == 971);
int main() {
    return order();
}
