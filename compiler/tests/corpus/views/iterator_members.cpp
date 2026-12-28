#include <array>
#include <iterator>
#include <ranges>
#include <type_traits>
struct Team {
    int cells[4];
    constexpr int* begin() { return cells; }
    constexpr const int* begin() const { return cells; }
    constexpr int* end() { return cells + 4; }
    constexpr const int* end() const { return cells + 4; }
    constexpr int* data() { return cells; }
    constexpr const int* data() const { return cells; }
    constexpr int size() const { return 4; }
    constexpr bool empty() const { return false; }
};
constexpr int probe() {
    Team slots{4, 1, 5, 6};
    int* it = std::begin(slots);
    auto list = std::ranges::subrange(slots);
    const auto& read = slots;
    static_assert(std::is_same_v<decltype(std::size(slots)), int>);
    static_assert(std::is_same_v<decltype(std::cbegin(slots)), const int*>);
    static_assert(std::is_same_v<decltype(std::data(read)), const int*>);
    if (std::empty(slots) || std::data(list) != it || std::cend(slots) != std::end(list)) return -1;
    return *std::begin(list) * 100 + *(std::cend(list) - 1) * 10 + std::size(list);
}
static_assert(probe() == 464);
int main() {
    return probe();
}
