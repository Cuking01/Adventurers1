#include <algorithm>
#include <array>

constexpr std::array<int, 5> prepare() {
    std::array<int, 5> out{};
    out.fill(7);
    int middle[] = {1, 5, 2};
    auto finish = std::copy(middle, middle + 3, out.begin() + 1);
    std::fill(finish, out.end(), 8);
    return out;
}
constexpr auto table = prepare();
static_assert(table.front() == 7 && table.back() == 8);
static_assert(table.data()[2] == 5);
int main() {
    return table[0] + table[1] + table[2] + table[3] + table[4];
}
