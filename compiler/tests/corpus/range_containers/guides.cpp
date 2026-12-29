#include <queue>
#include <ranges>
#include <stack>
#include <type_traits>
#include <vector>

int main() {
    std::vector<int> numbers{30, 20, 10, 2};
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_containers_ranges)
    std::deque q(std::from_range, numbers);
    std::stack high(std::from_range, q | std::views::reverse);
    std::queue low(std::from_range, q);
    std::priority_queue next(std::from_range, q, std::greater<int>{});
#else
    std::deque q(numbers.begin(), numbers.end());
    std::stack<int> high;
    for (int x : q | std::views::reverse) high.push(x);
    std::queue low(q);
    std::priority_queue next(q.begin(), q.end(), std::greater<int>{});
#endif
    static_assert(std::is_same_v<decltype(q), std::deque<int>>);
    static_assert(std::is_same_v<decltype(high), std::stack<int>>);
    static_assert(std::is_same_v<decltype(low), std::queue<int>>);
    static_assert(std::is_same_v<decltype(next), std::priority_queue<int, std::vector<int>, std::greater<int>>>);
    return high.top() + low.back() + next.top() + 8;
}
