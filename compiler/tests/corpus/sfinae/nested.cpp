#include <type_traits>
#include <utility>

template <class T, class = void> struct ReadsTier : std::false_type {};
template <class T>
struct ReadsTier<
    T, std::void_t<typename T::info::tier, decltype((void)std::declval<const T&>().stats().level())>>
    : std::true_type {};
struct Stats {
    using tier = int;
    int level() const;
};
struct Both {
    using info = Stats;
    Stats stats() const;
};
struct Missing {
    using info = Stats;
    bool stats() const;
};
struct MethodOnly {
    Stats stats() const;
};
static_assert(ReadsTier<Both>::value && !ReadsTier<Missing>::value);
static_assert(!ReadsTier<MethodOnly>::value && !ReadsTier<int>::value);
int main() {
    return ReadsTier<Both>::value;
}
