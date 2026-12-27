#include <utility>
constexpr int bump(bool high) {
    int x = 1, y = 2;
    auto&& target = high ? std::move(y) : std::move(x);
    ++target;
    return 10 * x + y;
}
static_assert(bump(true) == 13 && bump(false) == 22);
int main() {
    return bump(false);
}
