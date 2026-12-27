#include <type_traits>
#include <utility>

template <class T, class = void> struct Callable : std::false_type {};
template <class T> struct Callable<T, std::void_t<decltype(std::declval<T&>()(1))>> : std::true_type {};
struct Functor {
    int operator()(int) const;
};
using Good = int (*)(int);
using Wrong = int (*)(const int*);
using NoArgs = int (*)();
static_assert(Callable<Good>::value);
static_assert(!Callable<NoArgs>::value);
static_assert(!Callable<Wrong>::value);
static_assert(!Callable<int>::value);
int main() {
    return Callable<Functor>::value;
}
