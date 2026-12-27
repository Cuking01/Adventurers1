namespace sim::board::cells {
struct Slot {
    int hp;
};
constexpr int hp = 17;
} // namespace sim::board::cells
namespace arena = sim::board;
namespace party {
namespace registry = arena::cells;
using registry::Slot, registry::hp;
} // namespace party
namespace party {
constexpr Slot leader{hp};
}
namespace party::rules {
constexpr int bonus(Slot target) {
    return target.hp + 1;
}
} // namespace party::rules
namespace mirror = party::registry;
static_assert(party::rules::bonus(party::leader) == 18);
int main() {
    party::Slot target{6};
    return mirror::hp + party::registry::hp + party::rules::bonus(target);
}
