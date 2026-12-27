#include <expected>
#include <utility>

int main() {
    using Result = std::expected<int, int>;
    Result a;
    Result b(std::unexpect, 8);
    if (!a || *a != 0 || b || b.error() != 8) return -1;
    a = b;
    b.error() += 4;
    if (a || a.error() != 8) return -2;
    a = 5;
    b = a;
    b.value() = 6;
    if (!a || !b || *a != 5 || *b != 6) return -3;
    auto failure = std::unexpected<int>(3);
    failure.error() += 8;
    b = failure;
    if (b || b.error() != 11) return -4;
    a = std::move(b);
    if (a || b || a.error() != 11) return -5;
    b = std::unexpected<int>(9);
    int& current = a.emplace(17);
    current += 1;
    if (!a || *a != 18) return -6;
    return a.value_or(100) + b.error();
}
