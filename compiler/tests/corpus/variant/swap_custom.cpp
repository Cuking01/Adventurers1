#include <utility>
#include <variant>

namespace game {
int swaps = 0;
struct Order {
    int slot;
    explicit Order(int n) : slot(n) {}
    Order(const Order&) = delete;
    Order(Order&& other) : slot(other.slot) { other.slot = 0; }
    Order& operator=(Order&&) = delete;
};

void swap(Order& a, Order& b) {
    ++swaps;
    std::swap(a.slot, b.slot);
}
} // namespace game

int main() {
    using Action = std::variant<int, game::Order>;
    Action a(std::in_place_type<game::Order>, 5);
    Action b(std::in_place_type<game::Order>, 6);
    Action c = 7;
    std::swap(a, b);
    if (game::swaps != 1) return -1;
    b.swap(c);
    if (game::swaps != 1 || std::get<int>(b) != 7) return -2;
    a.swap(c);
    return game::swaps * 100 + std::get<1>(a).slot * 10 + std::get<1>(c).slot;
}
