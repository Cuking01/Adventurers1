#include <optional>
#include <type_traits>

namespace game {
int swaps;
struct Order {
    int id;
    explicit Order(int n) : id(n) {}
    Order(Order&& o) : id(o.id) { o.id = 0; }
    Order& operator=(Order&&) = delete;
};

void swap(Order& x, Order& y) {
    ++swaps;
    std::swap(x.id, y.id);
}
} // namespace game

using Slot = std::optional<game::Order>;
static_assert(std::is_swappable_v<Slot>);

int main() {
    Slot a(std::in_place, 4), b(std::in_place, 2), c;
    a.swap(b);
    if (game::swaps != 1 || a->id != 2 || b->id != 4) return -1;
    std::swap(a, c);
    if (game::swaps != 1 || a || c->id != 2) return -2;
    std::swap(b, c);
    return 10 * c->id + b->id;
}
