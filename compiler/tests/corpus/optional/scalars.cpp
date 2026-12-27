#include <optional>

int main() {
    std::optional<int> a;
    std::optional<int> b = std::nullopt;
    if (a || b.has_value() || a != b || a != std::nullopt) return -1;
    if (a.value_or(-6) != -6) return -2;
    a = 0;
    if (!a || *a != 0 || a == b || a == std::nullopt) return -3;
    a.value() = 8;
    const std::optional<int>& view = a;
    if (view.value() != *view || view != 8 || view.value_or(20) != 8) return -4;
    b = a;
    *a = 2;
    if (*b != 8) return -5;
    a = std::nullopt;
    a.reset();
    std::optional<bool> flag(false);
    if (!flag || *flag) return -6;
    return a.value_or(3) * 10 + *b;
}
