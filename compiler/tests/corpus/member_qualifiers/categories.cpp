#include <utility>

struct Probe {
    constexpr int tag() & { return 1; }
    constexpr int tag() const& { return 2; }
    constexpr int tag() && { return 3; }
    constexpr int tag() const&& { return 4; }
};

constexpr int categories() {
    Probe p{};
    const Probe c{};
    Probe&& named = std::move(p);
    int direct = p.tag() + 10 * c.tag() + 100 * Probe{}.tag() + 1000 * std::move(c).tag();
    int moved = named.tag() + 10 * std::move(named).tag() + 100 * static_cast<const Probe&&>(p).tag();
    return direct * 1000 + moved;
}

static_assert(categories() == 4321431);
int main() {
    return categories();
}
