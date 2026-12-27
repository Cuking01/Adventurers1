#include <tuple>

int main() {
    auto pair = std::make_tuple(2, 3);
    auto nested = std::make_tuple(pair);
    static_assert(std::tuple_size_v<decltype(nested)> == 1);
    std::get<0>(std::get<0>(nested)) += 5;
    auto apply = [](int x, int y) { return x * y; };
    return std::apply(apply, pair) * 100 + std::apply(apply, std::get<0>(nested));
}
