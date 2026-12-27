#include <array>
#include <expected>

int main() {
    using Row = std::array<int, 6>;
    std::expected<Row, int> left(std::in_place);
    std::expected<int, Row> right(std::unexpect);
    for (int i = 0; i < 6; ++i) {
        (*left)[i] = i + 3;
        right.error()[i] = 12 - i;
    }
    auto copy = right;
    auto saved = left;
    left = std::unexpected<int>(5);
    right = 19;
    if (left || !right || !saved || copy) return -1;
    if (saved->back() != 8 || copy.error().front() != 12) return -2;
    return saved->front() * 1000 + copy.error().back() * 100 + *right + left.error();
}
