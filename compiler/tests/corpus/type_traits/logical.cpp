#include <type_traits>
struct Poison;
using First = std::integral_constant<int, 2>;
using Second = std::integral_constant<int, 7>;
static_assert(std::conjunction_v<> && !std::disjunction_v<>);
static_assert(std::conjunction<First, Second>::value == 7);
static_assert(std::disjunction<First, Second>::value == 2);
static_assert(!std::conjunction_v<std::false_type, Poison>);
static_assert(std::disjunction_v<std::true_type, Poison>);
static_assert(std::negation_v<std::false_type>);
int main() {
    return std::conjunction<First, Second>::value + std::disjunction<First, Second>::value;
}
