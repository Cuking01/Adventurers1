#include <algorithm>
#include <array>

using Row = std::array<int, 3>;
constexpr const int& front(const Row& row) {
    return row[0];
}
constexpr int plus(int n) {
    return n + 1;
}

static_assert(std::min(4, 8) == 4);
static_assert(std::clamp(9, 2, 6) == 6);
static_assert(front(Row{5, 6, 7}) == 5);
static_assert(plus(Row{2, 4, 6}.back()) == 7);
int main() {
    return std::max(4, 7) + front(Row{1, 2, 3});
}

constexpr int twice(const int& value) {
    const int& alias = value;
    return alias * 2;
}
static_assert(twice(std::min(5, 3)) == 6);
