#include "line.hpp"
#include <string_view>

extern void observe(std::string_view, std::span<Enemy>);
extern Aim choose(std::span<const Enemy>, unsigned width, unsigned power);

unsigned long long decide() {
    static unsigned turn;
    constexpr const char* trace[] = {"60309", "10049", "00000", "03005", "67890", "70"};
    Enemy line[5];
    observe(trace[turn++ % 6], line);
    auto aim = choose(line, 3, 4);
    if (aim.slots.empty()) return 0;
    // Hundreds give the one-based left edge. The last two digits are damage.
    return 100 * (1 + (aim.slots.data() - line)) + aim.damage;
}
