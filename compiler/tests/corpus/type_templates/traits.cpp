#include <type_traits>
#include <utility>
struct Item {};
static_assert(std::is_same_v<std::remove_pointer_t<int* const>, int>);
static_assert(std::is_same_v<std::remove_const_t<const int*>, const int*>);
static_assert(std::is_same_v<std::remove_reference_t<const int&&>, const int>);
static_assert(std::is_same_v<std::remove_extent_t<int[3]>, int>);
static_assert(std::is_same_v<std::conditional_t<false, double, Item>, Item>);
static_assert(std::is_reference_v<int&> && std::is_reference_v<int&&>);
static_assert(std::is_rvalue_reference_v<Item&&> && !std::is_lvalue_reference_v<Item&&>);
static_assert(!std::is_const_v<const int&> && std::is_const_v<const int>);
static_assert(std::is_void_v<void> && !std::is_void_v<int>);
static_assert(std::is_pointer_v<int*> && !std::is_pointer_v<int>);
static_assert(std::is_array_v<const int[4]> && !std::is_array_v<int*>);
static_assert(std::is_integral_v<const int> && std::is_floating_point_v<double>);
static_assert(std::is_arithmetic_v<unsigned> && !std::is_arithmetic_v<Item>);
template<class T>
int score(T&& input) {
    using U = std::remove_cv_t<std::remove_reference_t<T>>;
    if constexpr (std::is_integral_v<U>) return input * 3;
    else return int(input * 5);
}
int main() {
    const int b = 5;
    return score(b) + score(2.5) + std::integral_constant<int, 4>::value;
}
