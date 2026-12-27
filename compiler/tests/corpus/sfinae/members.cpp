#include <type_traits>
#include <utility>

template <class T, class = void> struct Supports : std::false_type {};
template <class T>
struct Supports<
    T, std::void_t<typename T::template Rebind<int>, decltype(std::declval<T&>().template get<int>())>>
    : std::true_type {};
struct Valid {
    template <class U> using Rebind = U*;
    template <class U> U get() { return U{}; }
};
class Hidden {
    template <class U> using Rebind = U*;

  public:
    template <class U> U get() { return U{}; }
};
struct Incomplete {
    template <class U> using Rebind = U*;
};
static_assert(Supports<Valid>::value);
static_assert(!Supports<Hidden>::value);
static_assert(!Supports<Incomplete>::value);
int main() {
    return Supports<int>::value;
}
