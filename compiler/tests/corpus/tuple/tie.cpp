#include <tuple>

int main() {
    int x = 2, y = 8;
    int a = 0, b = 0;
    auto refs = std::tie(a, b);
    refs = std::tie(x, y);
    std::get<1>(refs) += x;
    int first = a * 10 + b;
    std::tie(x, y) = std::make_tuple(4, 3);
    const auto live = std::tie(a, b);
    std::apply([](int& m, int& n) { m += n; }, live);
    return first * 100 + a * 10 + x + y;
}
