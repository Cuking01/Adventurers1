#include <type_traits>

static_assert(!std::is_constructible_v<const int*&&, int*&>);
static_assert(!std::is_constructible_v<const int*&&, int* const&>);
static_assert(!std::is_convertible_v<int*&, const int*&&>);
static_assert(!std::is_convertible_v<int* const&, const int*&&>);
static_assert(!std::is_convertible_v<int*&, const int*&>);
static_assert(std::is_convertible_v<int*&, const int* const&>);
static_assert(std::is_convertible_v<int*&, const void*&&>);
static_assert(std::is_convertible_v<int(&)[3], const int*&&>);

int f(const int*&&) { return 1; }
int f(const int* const&) { return 42; }
int main() {
    int n = 0;
    int* source = &n;
    return f(source);
}
