#include <variant>

namespace battle {
struct Order {
    int slot;
};
int checks = 0;

bool operator==(const Order& a, const Order& b) {
    ++checks;
    return a.slot == b.slot;
}
// A type can support <= without supporting < or >.
bool operator<=(const Order& a, const Order& b) {
    checks += 10;
    return a.slot <= b.slot;
}
} // namespace battle

int main() {
    using Action = std::variant<int, battle::Order>;
    Action left = battle::Order{4};
    Action right = 8;
    if (left == right || left <= right || battle::checks != 0) return -1;
    right = battle::Order{5};
    if (left == right || !(left <= right)) return -2;
    left = battle::Order{5};
    if (!(left == right)) return -3;
    return battle::checks;
}
