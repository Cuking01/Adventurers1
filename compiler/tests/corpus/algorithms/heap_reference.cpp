#include <algorithm>
#include <array>
#include <functional>
struct Earlier {
    int* due;
    bool operator()(int a, int b) const { return due[a] > due[b]; }
};
int main() {
    int times[] = {9, 2, 5, 7, 3};
    Earlier order{times};
    std::array<int, 5> queue{0, 1, 2, 3, 4};
    auto compare = std::ref(order);
    std::make_heap(queue.begin(), queue.end(), compare);
    if (!std::is_heap(queue.begin(), queue.end(), compare) || queue.front() != 1) return -1;
    std::pop_heap(queue.begin(), queue.end(), compare);
    if (queue.back() != 1) return -2;
    times[1] = 6;
    std::push_heap(queue.begin(), queue.end(), compare);
    if (queue.front() != 4 || !std::is_heap(queue.begin(), queue.end(), compare)) return -3;
    std::sort_heap(queue.begin(), queue.end(), compare);
    int result = 0;
    for (int id : queue)
        result = result * 10 + id;
    return result;
}
