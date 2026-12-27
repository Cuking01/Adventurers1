#include <expected>

enum class Failure { empty, stale };

int main() {
    std::expected<bool, Failure> disabled(false);
    if (!disabled || *disabled || disabled.value_or(true)) return -1;
    std::expected<int*, Failure> empty(nullptr);
    if (!empty || *empty != nullptr) return -2;
    empty = std::unexpected<Failure>(Failure::empty);
    if (empty || empty.error() != Failure::empty) return -3;
    int value = 8;
    *empty.value_or(&value) += 3;
    empty = &value;
    **empty += 1;
    return value;
}
