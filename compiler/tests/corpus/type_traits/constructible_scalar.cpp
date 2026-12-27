#include <type_traits>
using Fn = int(double);
static_assert(std::is_default_constructible_v<int>);
static_assert(std::is_default_constructible_v<double*>);
static_assert(std::is_constructible_v<bool, int*>);
static_assert(std::is_constructible_v<bool, std::nullptr_t>);
static_assert(!std::is_convertible_v<std::nullptr_t, bool>);
static_assert(std::is_constructible_v<const int&, double>);
static_assert(std::is_constructible_v<int&, int&>);
static_assert(!std::is_constructible_v<int&, int>);
static_assert(!std::is_constructible_v<int&&, int&>);
static_assert(!std::is_constructible_v<int&, const int&>);
static_assert(!std::is_constructible_v<void, void>);
static_assert(!std::is_copy_constructible_v<void>);
static_assert(!std::is_move_constructible_v<void>);
static_assert(!std::is_constructible_v<Fn>);
static_assert(std::is_constructible_v<Fn*, Fn&>);
static_assert(!std::is_default_constructible_v<int[]>);
static_assert(std::is_default_constructible_v<int[3]>);
static_assert(!std::is_copy_constructible_v<int[3]>);
static_assert(std::is_copy_constructible_v<int&>);
static_assert(std::is_move_constructible_v<int&>);
static_assert(!std::is_default_constructible_v<int&>);
int main() {
    return 4;
}
