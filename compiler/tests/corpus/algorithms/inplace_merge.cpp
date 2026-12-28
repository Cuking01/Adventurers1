#include <algorithm>

struct Action {
    int tick;
    int id;
    Action(int t, int i) : tick(t), id(i) {}
    Action(const Action&) = delete;
    Action& operator=(const Action&) = delete;
    Action(Action&& src) : tick(src.tick), id(src.id) { src.id = 0; }
    Action& operator=(Action&& src) {
        tick = src.tick;
        id = src.id;
        src.id = 0;
        return *this;
    }
};
bool earlier(const Action& a, const Action& b) {
    return a.tick < b.tick;
}

int main() {
    Action timeline[] = {{2, 1}, {3, 2}, {3, 3}, {9, 4}, {1, 5}, {3, 6}, {4, 7}, {9, 8}};
    auto last = timeline + 8;
    std::inplace_merge(timeline, timeline + 4, last, earlier);
    if (!std::is_sorted(timeline, last, earlier)) return -1;
    int code = 0;
    for (const Action& a : timeline)
        code = 10 * code + a.id;
    // Same-tick actions in each original run retain their order.
    return code;
}
