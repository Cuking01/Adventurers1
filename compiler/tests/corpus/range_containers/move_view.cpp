#include <iterator>
#include <memory>
#include <ranges>
#include <type_traits>
#include <vector>

int main() {
    using Item = std::unique_ptr<int>;
    Item input[] = {std::make_unique<int>(6), std::make_unique<int>(7), std::make_unique<int>(8)};
#if defined(__ADV_CONTAINER_RANGES) || (defined(__cpp_lib_ranges_as_rvalue) && defined(__cpp_lib_ranges_to_container))
    auto moving = input | std::views::as_rvalue;
    static_assert(std::is_same_v<std::ranges::range_reference_t<decltype(moving)>, Item&&>);
    static_assert(std::ranges::borrowed_range<decltype(moving)>);
    if (moving.size() != 3 || !input[0]) return -1;
    auto values = moving | std::ranges::to<std::vector<Item>>();
#else
    std::vector<Item> values(std::make_move_iterator(input), std::make_move_iterator(input + 3));
#endif
    if (input[0] || input[1] || input[2]) return -2;
    auto prefix = values | std::views::take_while([](const Item& n) { return *n < 8; });
    std::vector<Item> out;
#if defined(__ADV_CONTAINER_RANGES) || (defined(__cpp_lib_ranges_as_rvalue) && defined(__cpp_lib_containers_ranges))
    out.append_range(prefix | std::views::as_rvalue);
    auto ids = std::views::iota(1, 3) | std::views::as_rvalue;
    static_assert(std::is_same_v<decltype(ids), decltype(std::views::iota(1, 3))>);
#else
    for (auto& n : prefix) out.push_back(std::move(n));
#endif
    if (out.size() != 2 || values[0] || values[1] || !values[2]) return -3;
    return 2 * (*out[0] + *out[1] + *values[2]);
}
