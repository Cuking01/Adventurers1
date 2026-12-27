#include <type_traits>
template <class T, class = void> struct Sized : std::false_type {};
template <class T> struct Sized<T, std::void_t<decltype(sizeof(T))>> : std::true_type {};
template <class T, class = void> struct CanReference : std::false_type {};
template <class T> struct CanReference<T, std::void_t<T&>> : std::true_type {};
struct Forward;
static_assert(!Sized<Forward>::value && Sized<Forward*>::value);
static_assert(!CanReference<void>::value && CanReference<Forward>::value);
int main() {
    return Sized<int>::value;
}
