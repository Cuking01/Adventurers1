#include <type_traits>

struct Plain {
    static int read(int);
};
struct Empty {};
struct Generic {
    template <class T> static constexpr T read(T n) { return n + 1; }
};
struct Member {
    template <class T> T read(T n) { return n + 2; }
};
struct Free : Generic {
    using Generic::read;
};
struct Overloads : Generic {
    using Generic::read;
    static constexpr int read(int n) { return n + 3; }
};
template <class T, class = void> struct Has : std::false_type {};
template <class T> struct Has<T, std::void_t<decltype(&T::template read<int>)>> : std::true_type {};
template <class T, class = void> struct Unique : std::false_type {};
template <class T> struct Unique<T, std::void_t<decltype(&T::read)>> : std::true_type {};

static_assert(!Has<Plain>::value && !Has<Empty>::value && Has<Generic>::value && Has<Member>::value);
static_assert(Has<Free>::value && Has<Overloads>::value && !Unique<Overloads>::value);
static_assert(Free::read(4) == 5 && Free::read<int>(8) == 9);
static_assert(Overloads::read(3) == 6 && Overloads::read<int>(3) == 4);

int main() {
    int (*read)(int) = Free::read;
    return read(4) + Overloads::read(3) + Overloads::read<int>(3);
}
