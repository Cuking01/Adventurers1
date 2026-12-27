#include <functional>

struct Slot {
    int amount;
    bool active;
};

int main() {
    Slot slot{6, true};
    auto [saved, before] = slot;
    auto& [value, enabled] = std::ref(slot).get();
    const auto& [observed, after] = std::cref(slot).get();
    value += 2;
    enabled = false;
    return saved * 100 + observed * 10 + before + after;
}
