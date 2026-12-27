#include <type_traits>
#include <utility>

template <template <class> class Op, class T, class = void> struct Detected : std::false_type {};
template <template <class> class Op, class T> struct Detected<Op, T, std::void_t<Op<T>>> : std::true_type {};

template <class T> using Key = typename T::key_type;
template <class T> using Read = decltype(std::declval<const T&>().get());
struct Item {
    using key_type = int;
    int get() const;
};
struct Named {
    using key_type = int;
};

// The alias can be cached before the first detection.
using Cached = Read<Item>;
static_assert(std::is_same_v<Cached, int>);
static_assert(Detected<Key, Named>::value);
static_assert(!Detected<Read, Named>::value);
static_assert(!Detected<Key, int>::value);
int main() {
    return Detected<Read, Item>::value + Detected<Key, Item>::value;
}
