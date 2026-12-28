#include <type_traits>
#include <utility>

template <class T, class U, class = void> struct Compare : std::false_type {};
template <class T, class U>
struct Compare<T, U, std::void_t<decltype(std::declval<T&>() != std::declval<U&>())>> : std::true_type {};

template <class T, class U, class = void> struct Select : std::false_type {};
template <class T, class U>
struct Select<T, U, std::void_t<decltype(true ? std::declval<T>() : std::declval<U>())>> : std::true_type {};

template <class T, class U, class = void> struct Distance : std::false_type {};
template <class T, class U>
struct Distance<T, U, std::void_t<decltype(std::declval<T>() - std::declval<U>())>> : std::true_type {};

struct Base {
    int n;
};
struct Derived : Base {};
struct Incomplete;
using Callback = int (*)(int);
using Field = int Base::*;
using Null = decltype(nullptr);
static_assert(!Compare<int*, int>::value && !Compare<int, int*>::value);
static_assert(!Compare<Callback, bool>::value && !Compare<Field, char>::value);
static_assert(!Compare<void*, Callback>::value && !Compare<Field, int*>::value);
static_assert(Compare<Callback, Null>::value && Compare<Field, Null>::value);
static_assert(Compare<Derived*, const Base*>::value && Compare<int*, const void*>::value);
static_assert(!Select<int*, int>::value && !Select<Callback, void*>::value);
static_assert(!Select<int*, double*>::value && !Select<Null, bool>::value);
static_assert(Select<const Base*, Derived*>::value && Select<Null, Callback>::value);
static_assert(Distance<const int*, int*>::value && Distance<int*, int>::value);
static_assert(!Distance<Incomplete*, int>::value && !Distance<void*, void*>::value);
static_assert(!Distance<void*, int>::value && !Distance<Callback, Callback>::value);
static_assert(!Distance<int*, Null>::value && !Distance<Null, Null>::value);

constexpr int* marker = nullptr;
constexpr Callback action = nullptr;
constexpr Field field = nullptr;
static_assert(marker == 0 && 0U == action && field == 0 && nullptr == 0);
static_assert(std::is_same_v<decltype(true ? marker : 0), int*>);
int main() {
    int n = 12;
    int* p = &n;
    return (nullptr == 0 && action == 0 && field == 0 && p != 0) ? *p : -1;
}
