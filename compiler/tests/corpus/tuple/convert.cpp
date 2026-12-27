#include <tuple>
#include <utility>

int main() {
    const std::pair input{4, 2.5};
    std::tuple values(input);
    static_assert(std::tuple_size_v<decltype(values)> == 2);
    std::tuple<double, int> converted(values);
    auto nested = std::make_tuple(input);
    static_assert(std::tuple_size_v<decltype(nested)> == 1);

    int first = 0, last = 0;
    std::tie(first, last) = input;
    std::tie(std::ignore, last) = std::pair{7, 9};
    return first * 100 + last * 10 + std::get<1>(converted) + std::get<0>(nested).first;
}
