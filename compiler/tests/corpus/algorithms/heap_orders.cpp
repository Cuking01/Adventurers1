#include <algorithm>

struct Event {
    int tick;
    int id;
};
struct Later {
    bool operator()(const Event& a, const Event& b) const {
        if (a.tick != b.tick) return a.tick > b.tick;
        return a.id > b.id;
    }
};

int main() {
    Event queue[8] = {{4, 5}, {8, 4}, {4, 2}, {3, 7}};
    Event* end = queue + 4;
    std::make_heap(queue, end, Later{});
    if (queue->id != 7) return -1;
    *end = Event{2, 1};
    ++end;
    std::push_heap(queue, end, Later{});
    int order = 0;
    while (queue != end) {
        if (!std::is_heap(queue, end, Later{})) return -2;
        std::pop_heap(queue, end, Later{});
        --end;
        order = order * 10 + end->id;
    }
    return order;
}
