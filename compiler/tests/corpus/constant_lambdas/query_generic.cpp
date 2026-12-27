#include <type_traits>
constexpr auto cost = [](auto value) {
    using T = decltype(value);
    if constexpr (std::is_same_v<T, int>)
        return value * 2;
    else
        return int(value + 0.5);
};
constexpr int ticket = cost(3.7) + cost(4);
static_assert(ticket == 12);
int main() {
    return ticket + cost(1.6);
}
