#include <algorithm>
struct Event {
    int tick;
    int id;
};
bool sooner(const Event& a, const Event& b) {
    return a.tick < b.tick;
}
int main() {
    const Event left[] = {{2, 1}, {8, 3}, {8, 4}, {9, 5}};
    const Event right[] = {{1, 2}, {8, 6}, {8, 7}, {8, 8}};
    Event ordered[8]{};
    auto end = std::merge(left, left + 4, right, right + 4, ordered, sooner);
    if (end != ordered + 8 || !std::is_sorted(ordered, end, sooner)) return -1;
    int code = 0;
    for (const auto& e : ordered)
        code = 10 * code + e.id;
    // Equal ticks keep their original order, with left events before right ones.
    if (code != 21346785) return -2;
    end = std::set_union(left, left + 4, right, right + 4, ordered, sooner);
    if (end != ordered + 6 || ordered[2].id != 3 || ordered[4].id != 8) return -3;
    end = std::set_intersection(left, left + 4, right, right + 4, ordered, sooner);
    if (end != ordered + 2 || ordered[0].id != 3 || ordered[1].id != 4) return -4;
    return code;
}
