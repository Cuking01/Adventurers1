#include <optional>

int main() {
    std::optional<std::optional<int>> outer;
    if (outer) return -1;
    outer.emplace();
    if (!outer || *outer) return -2;
    outer->emplace(6);
    auto copied = outer;
    outer->reset();
    if (!outer || *outer || !copied || !*copied) return -3;
    copied.reset();
    if (copied) return -4;
    return outer->value_or(5);
}
