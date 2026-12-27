#include <expected>

std::expected<int, int> target(const int* hp, int count) {
    if (count <= 0) return std::unexpected<int>(1);
    for (int i = 0; i < count; ++i)
        if (hp[i] > 0) return i;
    return std::unexpected<int>(2);
}

int main() {
    int hp[] = {8, 0, 5};
    const auto first = target(hp, 3);
    if (!first || first.value() != 0) return -1;
    hp[*first] = 0;
    auto next = target(hp, 3);
    if (next.value_or(-1) != 2) return -2;
    hp[next.value()] = 0;
    const auto none = target(hp, 3);
    if (none.has_value() || none.value_or(7) != 7) return -3;
    const auto invalid = target(hp, 0);
    if (invalid) return -4;
    return next.value() * 100 + none.error() * 10 + invalid.error();
}
