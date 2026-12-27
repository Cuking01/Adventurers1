#include <type_traits>

using F = int(int);
using Row = const int[4];
static_assert(std::is_same_v<std::add_const_t<int&>, int&>);
static_assert(std::is_same_v<std::add_const_t<int*>, int* const>);
static_assert(std::is_same_v<std::add_const_t<F>, F>);
static_assert(std::is_same_v<std::add_lvalue_reference_t<void>, void>);
static_assert(std::is_same_v<std::add_rvalue_reference_t<const void>, const void>);
static_assert(std::is_same_v<std::add_lvalue_reference_t<int&&>, int&>);
static_assert(std::is_same_v<std::add_rvalue_reference_t<int&>, int&>);
static_assert(std::is_same_v<std::add_rvalue_reference_t<const int>, const int&&>);
static_assert(std::is_same_v<std::add_lvalue_reference_t<F>, F&>);
static_assert(std::is_same_v<std::add_pointer_t<F&>, F*>);
static_assert(std::is_same_v<std::add_pointer_t<Row&&>, const int (*)[4]>);
static_assert(std::is_same_v<std::add_pointer_t<void>, void*>);

int main() {
    int n = 3;
    std::add_lvalue_reference_t<int> alias = n;
    std::add_pointer_t<int&> p = &alias;
    *p += 7;
    return n;
}
