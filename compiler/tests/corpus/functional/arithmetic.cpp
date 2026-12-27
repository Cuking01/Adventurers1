#include <functional>
#include <type_traits>

int main() {
    double half = 3.5;
    auto exact = std::plus<>{}(2, half);
    static_assert(std::is_same_v<decltype(exact), double>);
    int rounded = std::plus<int>{}(2, half);
    int difference = std::minus<>{}(12, 3);
    int product = std::multiplies<int>{}(rounded, difference);
    int quotient = std::divides<>{}(product, 4);
    int remainder = std::modulus<int>{}(product, 4);
    return int(exact * 100) + quotient + std::negate<>{}(remainder);
}
