#include <utility>

int main() {
    int a = 3, b = 4, x = 5, y = 6;
    std::pair<int&, int&> left{a, b};
    std::pair<int&, int&> right{x, y};
    std::swap(left, right);
    if (a != 5 || b != 6 || x != 3 || y != 4) return -1;
    left = right;
    left.first = 7;
    if (a != 7 || b != 4 || x != 3 || y != 4) return -2;
    left = std::pair{5, 8};
    std::pair<int, double> wider(left);
    if (wider.first != 5 || wider.second != 8) return -3;
    const std::pair<int, int> values{9, 2};
    right = values;
    left.swap(right);
    return a * 100 + b * 10 + x + y;
}
