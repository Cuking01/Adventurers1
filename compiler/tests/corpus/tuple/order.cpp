#include <tuple>

int main() {
    auto first = std::make_tuple(3, 6, 2);
    auto second = std::make_tuple(3, 6.5, 1);
    auto same = std::make_tuple(3, 6.0, 2);
    auto earlier = std::make_tuple(3, 6, 1);
    auto none = std::make_tuple();
    return (first < second) + (second > first) * 2 + (first == same) * 4 +
           (first <= same) * 8 + (second >= first) * 16 + (first != earlier) * 32 +
           (earlier < first) * 64 + (none == none) * 128;
}
