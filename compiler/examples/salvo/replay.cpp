#include "line.hpp"
#include <string_view>

// One digit per original slot. A zero stays in the line after a casualty.
void observe(std::string_view trace, std::span<Enemy> slots) {
    for (unsigned i = 0; i < slots.size(); ++i)
        slots[i].hp = i < trace.size() ? unsigned(trace[i] - '0') : 0;
}
