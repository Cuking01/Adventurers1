#include <iterator>
#include <type_traits>
#include <utility>
struct WriteOnly {
    int* begin();
    int* end();
};
template <class T, class = void> struct HasRead : std::false_type {};
template <class T>
struct HasRead<T, std::void_t<decltype(std::cbegin(std::declval<T&>()))>> : std::true_type {};
template <class T, class = void> struct HasSize : std::false_type {};
template <class T>
struct HasSize<T, std::void_t<decltype(std::ssize(std::declval<T&>()))>> : std::true_type {};
static_assert(!HasRead<WriteOnly>::value);
static_assert(!HasSize<WriteOnly>::value);
static_assert(HasRead<int[4]>::value);
static_assert(HasSize<int[4]>::value);
int main() {
    return 0;
}
