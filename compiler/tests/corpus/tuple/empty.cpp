#include <array>
#include <tuple>

int main() {
    auto none = std::make_tuple();
    static_assert(std::tuple_size_v<decltype(none)> == 0);
    std::array<int, 0> empty{};
    int calls = 0;
    auto count = [&]() { return ++calls; };
    int first = std::apply(count, none);
    int second = std::apply(count, empty);
    return first * 10 + second;
}
