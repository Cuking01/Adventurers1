#include <expected>
#include <optional>

// A small result cache can be empty, hold a success (including zero),
// or remember a failed lookup. Keep arithmetic within a 32-bit host int.
using Result = std::expected<int, int>;
using Slot = std::optional<Result>;

int main() {
    Slot cache[4];
    unsigned seed = 191;
    int checksum = 0;
    for (int turn = 0; turn < 96; ++turn) {
        seed = (seed * 251 + 101) % 65521;
        auto& slot = cache[seed % 4];
        int n = int(seed % 7);
        switch ((seed / 4) % 6) {
        case 0: slot.reset(); break;
        case 1: slot.emplace(n); break;
        case 2: slot.emplace(std::unexpect, n); break;
        case 3: if (slot) *slot = n; break;
        case 4: if (slot) *slot = std::unexpected(n); break;
        case 5: slot = cache[(seed + 1) % 4]; break;
        }
        if (slot) {
            if (*slot == std::unexpected(n)) checksum += 11;
            if (n == *slot) checksum += 23;
        }
        for (const auto& saved : cache) {
            int value = 17;
            if (saved) value = *saved ? **saved : -saved->error() - 1;
            checksum = (checksum * 29 + value + 9) % 1000003;
        }
    }
    return checksum;
}
