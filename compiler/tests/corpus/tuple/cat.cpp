#include <array>
#include <tuple>
#include <type_traits>
#include <utility>

int main() {
    const std::pair<int, bool> ready{3, true};
    std::array<int, 2> costs{4, 5};
    auto order = std::tuple_cat(ready, costs, std::make_tuple(2.5));
    static_assert(std::is_same_v<decltype(order), std::tuple<int, bool, int, int, double>>);
    costs[1] = 9;
    return std::apply([](int slot, bool enabled, int a, int b,
                         double factor) { return enabled ? slot * 10 + int((a + b) * factor) : 0; },
                      order);
}
