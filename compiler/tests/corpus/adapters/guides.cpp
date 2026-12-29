#include <deque>
#include <queue>
#include <stack>
#include <type_traits>
int main() {
    std::deque d(3, 4);
    static_assert(std::is_same_v<decltype(d), std::deque<int>>);
    int items[] = {3, 1, 2};
    std::queue q(items, items + 3);
    std::stack s(items, items + 3);
    static_assert(std::is_same_v<decltype(q), std::queue<int>>);
    static_assert(std::is_same_v<decltype(s), std::stack<int>>);
    std::queue<int> a;
    std::swap(q, a);
    return d.front() + s.top() + a.back();
}
