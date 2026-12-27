#include <array>
#include <utility>

int main() {
    std::array<int, 3> left{2, 4, 6}, right{2, 5, 1};
    auto old = left;
    if (!(left < right && left <= right && right > left && right >= left)) return -1;
    if (left != old || left == right) return -2;
    std::swap(left, right);
    if (right != old || left[1] != 5) return -3;
    std::array<int, 0> a{}, b{};
    if (a != b || a < b || b > a || !(a <= b) || !(a >= b)) return -4;
    return 100 * left[0] + 10 * left[1] + left[2];
}
