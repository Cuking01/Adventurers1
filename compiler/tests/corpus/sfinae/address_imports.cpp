#include <type_traits>
#include <utility>

template <class T, class = void> struct CanRead : std::false_type {};
template <class T> struct CanRead<T, std::void_t<decltype(&T::read)>> : std::true_type {};
template <class T, class = void> struct CanPoint : std::false_type {};
template <class T> struct CanPoint<T, std::void_t<decltype(&std::declval<T&>().read)>> : std::true_type {};

struct Left {
    int read(int);
};
struct Right {
    int read(double);
};
struct Single : private Left {
    using Left::read;
};
struct Both : Left, Right {
    using Left::read;
    using Right::read;
};
class Private : public Left {
    using Left::read;
};
struct Counter {
    int read;
};
struct Static {
    static int read();
};
struct Ambiguous {
    static int read(int);
    static int read(double);
};

static_assert(CanRead<Single>::value && !CanRead<Both>::value && !CanRead<Private>::value);
static_assert(!CanPoint<Left>::value && !CanPoint<Both>::value);
static_assert(CanPoint<Counter>::value && CanPoint<Static>::value);
static_assert(!CanPoint<Ambiguous>::value);
int main() {
    return CanRead<Single>::value + CanPoint<Static>::value;
}
