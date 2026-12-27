#include <array>
#include <tuple>

int main() {
    auto empty = std::tuple_cat();
    std::array<int, 0> no_slots{};
    auto zero = std::tuple_cat(empty, no_slots, std::tuple<>{});
    static_assert(std::tuple_size_v<decltype(zero)> == 0);
    auto slots = std::tuple_cat(empty, std::pair{1, 2}, no_slots, std::tuple{4}, empty);
    static_assert(std::tuple_size_v<decltype(slots)> == 3);
    return std::apply([](int a, int b, int c) { return 100 * a + 10 * b + c; }, slots) +
           std::apply([] { return 5; }, zero);
}
