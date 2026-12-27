#include <array>
#include <tuple>
#include <utility>

int main() {
    std::tuple<int, double, int> stats(2, 1.5, 7);
    std::pair pair{2, 7};
    std::array single{3};
    const auto& stable = stats;
#if REJECT_CASE == 1
    return std::get<3>(stats);
#elif REJECT_CASE == 2
    return std::get<0>(std::tuple<>{});
#elif REJECT_CASE == 3
    return std::get<2>(pair);
#elif REJECT_CASE == 4
    return std::get<1>(single);
#elif REJECT_CASE == 5
    return std::get<int>(stats);
#elif REJECT_CASE == 6
    return std::get<bool>(stats);
#elif REJECT_CASE == 7
    std::get<0>(stable) = 42;
    return 0;
#elif REJECT_CASE == 8
    std::tuple_element_t<3, decltype(stats)> invalid = 1;
    return invalid;
#else
    return std::get<0>(stats) + std::get<2>(stable) + std::get<1>(pair) +
           std::get<0>(single) + int(std::get<double>(stable));
#endif
}
