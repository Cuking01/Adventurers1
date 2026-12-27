#include <array>

int main() {
    std::array hp{5, 8, 12};
    static_assert(std::tuple_size_v<decltype(hp)> == 3);
    std::tuple_element_t<1, decltype(hp)> heal = 4;
    std::get<1>(hp) += heal;
    const auto& view = hp;
    return std::get<1>(view) * 10 + std::get<0>(view);
}
