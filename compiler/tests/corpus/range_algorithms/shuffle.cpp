#include <algorithm>
#include <cstdint>
#include <memory>
#include <ranges>
#include <type_traits>
#include <vector>

struct Engine {
    using result_type = std::uint64_t;
    result_type value = 1;
    static constexpr result_type min() { return 0; }
    static constexpr result_type max() { return 1; }
    result_type operator()() {
        value = value * 6364136223846793005ULL + 1;
        return value >> 63;
    }
};
struct Stop {
    int* end = nullptr;
    bool operator==(int* p) const { return p == end; }
    bool operator!=(int* p) const { return p != end; }
};
bool operator==(int* p, Stop s) { return p == s.end; }
bool operator!=(int* p, Stop s) { return p != s.end; }

int main() {
    Engine g;
    std::vector<std::unique_ptr<int>> items;
    for (int i = 0; i < 7; ++i) items.emplace_back(std::make_unique<int>(i));
    auto end = std::ranges::shuffle(items, g);
    if (end != items.end()) return -1;
    int seen = 0;
    for (auto& item : items) {
        if (!item || *item < 0 || *item >= 7) return -2;
        seen |= 1 << *item;
    }
    if (seen != 127) return -3;
    int copy[] = {4, 5, 6, 7};
    auto last = std::ranges::shuffle(copy, Stop{copy + 4}, Engine{});
    if (last != copy + 4) return -4;
    std::sort(copy, last);
    for (int i = 0; i < 4; ++i) if (copy[i] != 4 + i) return -5;
    using Result = decltype(std::ranges::shuffle(std::vector<int>{}, g));
    static_assert(std::is_same_v<Result, std::ranges::dangling>);
    return 42;
}
