#include <optional>
#include <type_traits>
#include <utility>

struct NoCmp {};
struct Key {
    bool operator<(const Key&) const { return true; }
};
struct BadResult {
    void operator==(const BadResult&) const {}
};
template <class T, class U, class = void> struct CanEq : std::false_type {};
template <class T, class U>
struct CanEq<T, U, std::void_t<decltype(std::declval<const T&>() == std::declval<const U&>())>>
    : std::true_type {};
template <class T, class U, class = void> struct CanLess : std::false_type {};
template <class T, class U>
struct CanLess<T, U, std::void_t<decltype(std::declval<const T&>() < std::declval<const U&>())>>
    : std::true_type {};
using None = std::optional<NoCmp>;
using OnlyLess = std::optional<Key>;
using Bad = std::optional<BadResult>;
static_assert(!CanEq<None, None>::value);
static_assert(!CanEq<Bad, Bad>::value);
static_assert(!CanEq<OnlyLess, OnlyLess>::value);
static_assert(!CanEq<OnlyLess, int>::value);
static_assert(CanEq<None, std::nullopt_t>::value);
static_assert(CanLess<OnlyLess, OnlyLess>::value);
static_assert(!CanLess<None, NoCmp>::value);
static_assert(CanLess<None, std::nullopt_t>::value);
int main() {
    return 42;
}
