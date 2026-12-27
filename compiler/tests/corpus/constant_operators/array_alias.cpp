#include <array>

using Slots = std::array<int, 4>;

constexpr int& pick(Slots& slots, bool upper) {
    return upper ? slots.back() : slots.front();
}
constexpr int& relay(Slots& slots) {
    return pick(slots, true);
}
constexpr int run() {
    Slots slots{2, 4, 6, 8};
    pick(slots, false) += 1;
    int& value = relay(slots);
    value -= 1;
    return slots[0] * 10 + slots[3];
}

static_assert(run() == 37);
static_assert(Slots{2, 4, 6, 8}[2] == 6);
int main() {
    return run();
}
