#include <type_traits>
#include <variant>

template <class T> int code(T value) {
    if constexpr (std::is_same_v<T, bool>)
        return value ? 9 : 8;
    else
        return value;
}

int main() {
    using Slot = std::variant<int, bool>;
    Slot first = 1, second = 2, third = 3;
    int calls = 0;
    auto visit = [&](auto a, auto b, auto c) {
        ++calls;
        return 100 * code(a) + 10 * code(b) + code(c);
    };
    int sum = 0;
    for (int mask = 0; mask != 8; ++mask) {
        if (mask & 1)
            first = true;
        else
            first = 1;
        if (mask & 2)
            second = false;
        else
            second = 2;
        if (mask & 4)
            third = true;
        else
            third = 3;
        sum += (mask + 1) * std::visit(visit, first, second, third);
    }
    return sum * 10 + calls;
}
