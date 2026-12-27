#include <cstddef>
#include <type_traits>
struct Box {
    operator int() const { return 4; }
};
enum class Action : unsigned { Wait };
static_assert(std::is_signed_v<int> && std::is_signed_v<const double>);
static_assert(std::is_unsigned_v<unsigned> && std::is_unsigned_v<const bool>);
static_assert(!std::is_unsigned_v<int> && !std::is_signed_v<bool>);
static_assert(!std::is_signed_v<Action> && !std::is_unsigned_v<Action>);
static_assert(!std::is_signed_v<Box> && !std::is_unsigned_v<Box>);
static_assert(!std::is_signed_v<const int&> && !std::is_unsigned_v<unsigned*>);
static_assert(std::is_null_pointer_v<decltype(nullptr)> && std::is_null_pointer_v<const std::nullptr_t>);
static_assert(!std::is_null_pointer_v<void*> && !std::is_null_pointer_v<int>);
static_assert(std::is_fundamental_v<void> && std::is_fundamental_v<const double>);
static_assert(std::is_fundamental_v<std::nullptr_t> && !std::is_fundamental_v<Box>);
static_assert(std::is_signed_v<char> == (static_cast<char>(-1) < 0));
int main() {
    std::nullptr_t empty = nullptr;
    int* p = empty;
    if (p) return -1;
    return std::is_unsigned<bool>::value + std::is_signed<int>{}();
}
