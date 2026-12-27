#include <array>
constexpr std::array<int, 3> score{{2, 3, 5}};
constexpr int run(int bonus) {
    auto [head, middle, last] = score;
    head += bonus;
    last += middle;
    const auto& [x, y, z] = score;
    return head * 100 + last * 10 + x + y + z;
}
static_assert(run(1) == 390);
int main() {
    return run(2);
}
