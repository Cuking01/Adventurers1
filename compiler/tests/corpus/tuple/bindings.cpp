#include <tuple>

int main() {
    auto data = std::make_tuple(4, 2.5, false);
    auto [copy, weight, skip] = data;
    auto& [resource, scale, ready] = data;
    resource += 3;
    scale *= 2;
    ready = true;
    const auto& [hp, factor, active] = data;
    return copy * 100 + int(weight * 2) + skip + hp * int(factor) + active;
}
