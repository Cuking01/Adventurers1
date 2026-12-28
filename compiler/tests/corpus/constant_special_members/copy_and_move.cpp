#include <utility>
struct Item {
    int value;
    constexpr Item(int n) : value(n) {}
    constexpr Item(const Item& item) : value(item.value + 1) {}
    constexpr Item(Item&& item) : value(item.value + 2) { item.value = 0; }
};

constexpr int run() {
    Item source{4};
    Item copy = source;
    Item moved = std::move(source);
    return source.value + copy.value * 10 + moved.value;
}

static_assert(run() == 56);
int main() {
    return run();
}
