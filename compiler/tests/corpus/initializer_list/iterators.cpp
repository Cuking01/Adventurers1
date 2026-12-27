#include <array>
#include <iterator>

int main() {
    int values[] = {1, 4, 7};
    *std::begin(values) = 3;
    if (std::size(values) != 3 || std::end(values) != values + 3) return -1;
    std::array<int, 2> pair{{5, 6}};
    *std::begin(pair) += values[0];
    const std::array<int, 2>& view = pair;
    if (std::size(view) != 2 || std::end(view) != std::end(pair)) return -2;
    return *std::begin(view) * 10 + *(std::end(pair) - 1);
}
