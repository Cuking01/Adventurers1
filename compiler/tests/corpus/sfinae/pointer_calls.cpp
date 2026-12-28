#include <type_traits>
#include <utility>
void take(int*);
template <class T, class = void> struct Accept : std::false_type {};
template <class T> struct Accept<T, std::void_t<decltype(take(std::declval<T>()))>> : std::true_type {};
template <class T> T get();
template <class T, class = void> struct Value : std::false_type {};
template <class T> struct Value<T, std::void_t<decltype(take(get<T>()))>> : std::true_type {};
template <class T, class = void> struct Literal : std::false_type {};
template <class T> struct Literal<T, std::void_t<decltype(std::declval<T>() == 0)>> : std::true_type {};
static_assert(Accept<int*>::value && Accept<decltype(nullptr)>::value);
static_assert(!Accept<int>::value && !Accept<bool>::value);
static_assert(Value<int*>::value && Value<decltype(nullptr)>::value);
static_assert(!Value<int>::value && !Value<unsigned>::value);
static_assert(Literal<int*>::value && Literal<int>::value);
int main() {
    return Value<int*>::value + Literal<int*>::value;
}
