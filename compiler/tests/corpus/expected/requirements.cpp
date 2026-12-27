#include <expected>
#include <optional>
#include <utility>

int checked_value(int mode) {
    if (mode == 1) return std::optional<int>().value();
    if (mode == 2) return std::expected<int, int>(std::unexpect, 9).value();
    if (mode == 3) {
        std::expected<void, int> failed(std::unexpect, 8);
        std::move(failed).value();
    }
    const std::expected<int, int> result(9);
    return std::move(result).value();
}

int main() {
#if REJECT_CASE == 1
    auto value = std::optional<int>(5).and_then([](int i) { return i; });
#elif REJECT_CASE == 2
    auto value = std::optional<int>().or_else([] { return std::optional<bool>(); });
#elif REJECT_CASE == 3
    auto value = std::expected<int, bool>(5).and_then([](int n) { return std::expected<int, int>(n); });
#elif REJECT_CASE == 4
    auto value = std::expected<void, int>().or_else([](int) { return std::expected<int, int>(1); });
#endif
    return checked_value(0);
}
