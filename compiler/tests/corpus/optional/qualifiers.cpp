#include <optional>
#include <utility>

int kind(int&) {
    return 1;
}
int kind(const int&) {
    return 2;
}
int kind(int&&) {
    return 3;
}
int kind(const int&&) {
    return 4;
}

struct Copy {
    int n;
    explicit Copy(int k) : n(k) {}
    Copy(const Copy& other) : n(other.n + 1) {}
    Copy(const Copy&& other) : n(other.n + 2) {}
};

int main() {
    std::optional<int> v = 9;
    const auto& c = v;
    int by_value = kind(v.value()) * 1000 + kind(c.value()) * 100 + kind(std::move(v).value()) * 10 +
                   kind(std::move(c).value());
    int by_star = kind(*v) * 1000 + kind(*c) * 100 + kind(*std::move(v)) * 10 + kind(*std::move(c));
    if (by_value != 1234 || by_star != 1234) return -1;
    const std::optional<Copy> original(std::in_place, 5);
    auto copy = std::move(original);
    auto fallback = std::move(original).value_or(Copy(0));
    return copy->n * 10 + fallback.n;
}
