#include <type_traits>
#include <utility>

template <class T, class = void> struct HasScore : std::false_type {};
template <class T>
struct HasScore<T, std::void_t<decltype(T::score), decltype(std::declval<T&>().score)>> : std::true_type {};
struct Normal {
    int score;
};
struct Reference {
    int& score;
};
struct Mutable {
    mutable int score;
};
class Hidden {
    int score;
};
struct Empty {};
static_assert(HasScore<Normal>::value);
static_assert(HasScore<Reference>::value);
static_assert(HasScore<Mutable>::value);
static_assert(!HasScore<Hidden>::value && !HasScore<Empty>::value);
template <class T, class = void> struct Rvalue : std::false_type {};
template <class T>
struct Rvalue<T, std::enable_if_t<std::is_rvalue_reference_v<decltype((std::declval<T>().score))>>>
    : std::true_type {};
static_assert(Rvalue<Normal>::value);
static_assert(!Rvalue<Reference>::value);
int main() {
    return HasScore<Normal>::value + Rvalue<Normal&>::value;
}
