#include <type_traits>

struct Int {
  protected:
    static constexpr int read(int n) { return n + 2; }
};
struct Real {
    static constexpr int read(double n) { return int(n) + 7; }
};
struct Public : private Int {
    using Int::read;
};
class Private : public Real {
    using Real::read;
};
struct Both : private Int, private Real {
    using Int::read;
    using Real::read;
};
struct Further : Public {};
struct Again : private Public {
    using Public::read;
};
struct Blocked : private Public {};
struct Hidden : private Int {
    using Int::read;
    static constexpr int read(int n) { return n + 10; }
};

template <class T, class = void> struct HasAddress : std::false_type {};
template <class T> struct HasAddress<T, std::void_t<decltype(&T::read)>> : std::true_type {};
template <class T, class = void> struct HasCall : std::false_type {};
template <class T> struct HasCall<T, std::void_t<decltype(T::read(5))>> : std::true_type {};

static_assert(HasAddress<Public>::value && HasCall<Public>::value);
static_assert(HasAddress<Further>::value && HasCall<Further>::value);
static_assert(HasAddress<Again>::value && !HasAddress<Blocked>::value);
static_assert(!HasAddress<Private>::value && !HasCall<Private>::value);
static_assert(!HasAddress<Both>::value && HasCall<Both>::value);
static_assert(HasAddress<Hidden>::value && Hidden::read(2) == 12);
constexpr auto read = &Public::read;
constexpr int (*left)(int) = Both::read;
constexpr int (*right)(double) = &Both::read;
static_assert(read(3) == 5 && Public::read(4) == 6 && read == left);
static_assert(left(4) == 6 && right(1.0) == 8 && Both::read(8.0) == 15);
static_assert(right == &Real::read);

int main() {
    int (*a)(int) = &Both::read;
    int (*b)(double) = Both::read;
    auto c = &Public::read;
    return Further::read(1) + Again::read(2) + a(4) + b(1.0) + c(5) + Both::read(3) + Public::read(8) +
           Hidden::read(0);
}
