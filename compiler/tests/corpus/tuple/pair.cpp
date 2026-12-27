#include <utility>

int main() {
    std::pair item{3, 2.5};
    static_assert(std::tuple_size_v<decltype(item)> == 2);
    std::tuple_element_t<0, decltype(item)> next = 7;
    std::get<int>(item) = next;
    const auto& view = item;
    return std::get<0>(view) * 10 + int(std::get<1>(view) * 2);
}
