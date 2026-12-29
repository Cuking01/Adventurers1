#include <memory>
#include <ranges>
#include <set>
#include <utility>

struct Direction {
    int sign;
    bool operator()(int a, int b) const { return sign > 0 ? a < b : a > b; }
};
struct Total {
    int value;
    explicit Total(std::unique_ptr<int> start, int n) : value(*start + n) {}
    void emplace_back(int x) { value += x; }
};
int main() {
    int input[] = {1, 5, 3};
    Direction descending{-1};
    using Ranked = std::set<int, Direction>;
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_ranges_to_container)
    auto collect = std::ranges::to<Ranked>(descending);
    descending.sign = 1;
    auto keys = input | collect;
    auto twice = (input | std::views::drop(1)) | collect;
#else
    Ranked keys(input, input + 3, descending);
    Ranked twice(input + 1, input + 3, descending);
#endif
#ifdef __ADV_CONTAINER_RANGES
    auto sum = std::ranges::to<Total>(std::make_unique<int>(20), 8);
    auto total = input | std::move(sum);
#else
    Total total(std::make_unique<int>(20), 8);
    for (int n : input) total.emplace_back(n);
#endif
    if (*twice.begin() != 5 || twice.size() != 2) return -1;
    return *keys.begin() + total.value;
}
