#include <variant>

int main() {
    using V = std::variant<int, bool, int>;
    V v(std::in_place_index<2>, 12);
    if (v.index() != 2 || std::get_if<0>(&v)) return -1;
    int n = std::get<2>(v);
    v.emplace<0>(31) += 1;
    if (v.index() != 0 || std::get_if<2>(&v)) return -2;
    V other(std::in_place_type<bool>, true);
    if (!std::get<bool>(other)) return -3;
    other.emplace<bool>(false);
    if (std::get<1>(other)) return -4;
    return n + std::get<0>(v);
}
