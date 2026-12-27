#include <type_traits>
#include <utility>

template <class T, class = void> struct CanIndex : std::false_type {};
template <class T> struct CanIndex<T, std::void_t<decltype(std::declval<T&>()[0])>> : std::true_type {};
struct Table {
    int& operator[](int);
};
template <class T, class = void> struct Remainder : std::false_type {};
template <class T> struct Remainder<T, std::void_t<decltype(std::declval<T>() % 2)>> : std::true_type {};

static_assert(CanIndex<Table>::value && CanIndex<int*>::value);
static_assert(CanIndex<int[3]>::value && !CanIndex<int>::value);
static_assert(Remainder<int>::value && !Remainder<double>::value);
int main() {
    return CanIndex<Table>::value + Remainder<Table>::value;
}
