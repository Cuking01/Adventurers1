#include <optional>
int main() {
    std::optional<int> a;
    if (!(std::nullopt == a) || std::nullopt != a || 1 == a || !(1 != a)) return 1;
    a = 9;
    if (std::nullopt == a || !(std::nullopt != a) || !(9 == a) || 9 != a) return 2;
    return 20 + (8 != a) + (8 == a);
}
