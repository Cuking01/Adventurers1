#include <functional>
#include <queue>
#include <ranges>
#include <stack>
#include <vector>

int main() {
    int input[] = {10, 9, 7};
    auto next = std::views::iota(2, 6);
    using Min = std::priority_queue<int, std::vector<int>, std::greater<int>>;
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_containers_ranges)
    std::queue<int> q(std::from_range, input);
    std::stack<int> s(std::from_range, input);
    Min heap(std::from_range, input, std::greater<int>{});
    q.push_range(next);
    s.push_range(next);
    heap.push_range(next);
#else
    std::queue<int> q;
    std::stack<int> s;
    Min heap;
    for (int n : input) { q.push(n); s.push(n); heap.push(n); }
    for (int n : next) { q.push(n); s.push(n); heap.push(n); }
#endif
    if (q.size() != 7 || q.front() != 10 || q.back() != 5 || s.top() != 5) return -1;
    int sorted[] = {2, 3, 4, 5, 7, 9, 10};
    for (int n : sorted) {
        if (heap.top() != n) return -2;
        heap.pop();
    }
    return heap.empty() ? 42 : -3;
}
