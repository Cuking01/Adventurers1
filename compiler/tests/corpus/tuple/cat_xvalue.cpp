#include <tuple>
#include <type_traits>
#include <utility>
int main() {
    int x = 3, y = 5;
    auto refs = std::tuple_cat(std::forward_as_tuple(x, std::move(y)));
    static_assert(std::is_same_v<decltype(refs), std::tuple<int&, int&&>>);
    static_assert(std::is_same_v<decltype(std::get<1>(std::move(refs))), int&&>);
    std::get<0>(refs) = 4;
    std::apply(
        [](int& value, int&& factor) {
            value *= factor;
            factor = 0;
        },
        std::move(refs));
    return x + y;
}
