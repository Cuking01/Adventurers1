#include <tuple>
#include <utility>

int main() {
    int x = 1, y = 2, a = 3, b = 4;
    auto left = std::tie(x, y);
    auto right = std::tie(a, b);
    std::swap(left, right);
    int result = x * 1000 + y * 100 + a * 10 + b;
    left.swap(right);
    return result * 10 + x + b;
}
