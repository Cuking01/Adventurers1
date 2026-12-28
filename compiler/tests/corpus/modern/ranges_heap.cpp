#include <algorithm>
#include <array>
#include <ranges>
struct Task {
    int id;
    int priority;
};
constexpr int check() {
    Task queue[] = {{1, 4}, {2, 1}, {3, 8}, {4, 5}, {5, 9}};
    auto end = std::ranges::make_heap(queue, queue + 4, {}, &Task::priority);
    if (end != queue + 4 || queue[0].id != 3) return -1;
    if (std::ranges::is_heap(queue, {}, &Task::priority)) return -2;
    if (std::ranges::is_heap_until(queue, {}, &Task::priority) != end) return -3;
    if (std::ranges::push_heap(queue, {}, &Task::priority) != queue + 5 || queue[0].id != 5) return -4;
    if (std::ranges::pop_heap(queue, {}, &Task::priority) != queue + 5 || queue[4].id != 5) return -5;
    std::ranges::sort_heap(queue, queue + 4, {}, &Task::priority);
    return 10 * queue[0].id + queue[3].id;
}
static_assert(check() == 23);
int main() {
    return check();
}
