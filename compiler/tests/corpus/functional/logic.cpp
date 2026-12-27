#include <functional>

int main() {
    bool active = std::logical_and<>{}(4, true);
    bool blocked = std::logical_or<bool>{}(false, false);
    bool allowed = std::logical_not<>{}(blocked);
    unsigned mask = std::bit_or<unsigned>{}(4u, 3u);
    unsigned flags = std::bit_xor<>{}(mask, 1u);
    unsigned low = std::bit_and<>{}(std::bit_not<unsigned>{}(flags), 15u);
    return int(low) + 10 * active + 20 * allowed;
}
