#include <any>
#include <functional>
#include <utility>

int inspect(int mode) {
    if (mode == 1) {
        std::function<int()> empty;
        return empty();
    }
    if (mode == 2) {
        std::move_only_function<int()> empty;
        return empty();
    }
    if (mode == 3) {
        int (*null_function)() = nullptr;
        std::function_ref<int()> ref(null_function);
        return 0;
    }
    std::any value;
    if (mode == 4) return std::any_cast<int>(value);
    value = 42;
    if (mode == 5) return std::any_cast<unsigned&>(value);
    if (mode == 6) return std::any_cast<const unsigned&>(std::as_const(value));
    if (mode == 7) return std::any_cast<unsigned>(std::move(value));
    return std::any_cast<unsigned>(&value) ? 0 : std::any_cast<int>(value);
}
