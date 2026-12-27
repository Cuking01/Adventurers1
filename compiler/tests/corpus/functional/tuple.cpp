#include <tuple>
#include <functional>
#include <type_traits>

int main() {
    int hp = 20, cost = 3;
    auto args = std::make_tuple(std::ref(hp), std::cref(cost));
    static_assert(std::is_same_v<decltype(args), std::tuple<int&, const int&>>);
    auto snapshots = std::make_tuple(hp, cost);
    cost = 6;
    std::apply([](int& left, const int& amount) { left -= amount; }, args);
    const auto& live = args;
    std::get<0>(live) += 1;
    return hp * 100 + std::get<0>(snapshots) + std::get<1>(snapshots);
}
