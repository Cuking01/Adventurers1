#include <algorithm>
#include <ranges>

struct Stop {
    const int* end;
};
constexpr bool operator==(const int* pos, Stop end) {
    return pos == end.end;
}

struct Queue {
    const int* data;
    int used;
    constexpr const int* begin() const { return data; }
    constexpr Stop end() const { return {data + used}; }
};

int main() {
    int buffer[] = {6, 1, 5, 1, 4, 8};
    const Queue queue{buffer, 5};
    static_assert(std::is_same_v<std::ranges::iterator_t<const Queue>, const int*>);
    static_assert(std::is_same_v<std::ranges::sentinel_t<const Queue>, Stop>);
    auto stop = queue.end();
    auto matches = std::ranges::count(buffer, stop, 1);
    auto largest = std::ranges::max_element(buffer, stop);
    if (largest != buffer || std::ranges::find(queue, 8) != stop) return -1;
    auto smallest = std::ranges::min_element(queue);
    auto three = std::ranges::find_if(buffer + 1, stop, [](int x) { return x > 3; });
    return 100 * matches + 10 * (smallest - buffer) + (three - buffer);
}
