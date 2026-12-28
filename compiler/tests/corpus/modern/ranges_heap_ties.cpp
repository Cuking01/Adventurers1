#include <algorithm>
#include <ranges>

struct Cast {
    int id;
    Cast(int value) : id(value) {}
    Cast(const Cast&) = delete;
    Cast& operator=(const Cast&) = delete;
    Cast(Cast&& other) : id(other.id) { other.id = -1; }
    Cast& operator=(Cast&& other) {
        if (this != &other) {
            id = other.id;
            other.id = -1;
        }
        return *this;
    }
    int tick() const { return id % 3; }
};

int main() {
    Cast queue[] = {4, 5, 1, 6, 3, 7, 0, 2};
    auto later = std::ranges::greater{};
    for (int n = 1; n <= 8; ++n) {
        auto end = std::ranges::push_heap(queue, queue + n, later, &Cast::tick);
        if (end != queue + n || !std::ranges::is_heap(queue, end, later, &Cast::tick)) return -1;
    }
    int mask = 0, previous = -1;
    for (int n = 8; n > 0; --n) {
        auto end = std::ranges::pop_heap(queue, queue + n, later, &Cast::tick);
        if (end != queue + n) return -2;
        const Cast& next = queue[n - 1];
        if (next.id < 0 || next.id >= 8 || next.tick() < previous) return -3;
        mask |= 1 << next.id;
        previous = next.tick();
    }
    return mask;
}
