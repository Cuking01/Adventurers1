#include <algorithm>

struct Event {
    int tick;
    int id;
};

int main() {
    Event events[] = {{2, 1}, {5, 4}, {5, 3}, {6, 9}};
    auto start = std::lower_bound(events, events + 4, 5, [](const Event& e, int tick) {
        return e.tick < tick;
    });
    auto stop = std::upper_bound(events, events + 4, 5, [](int tick, const Event& e) {
        return tick < e.tick;
    });
    return start->id * 100 + stop->id * 10 + static_cast<int>(stop - start);
}
