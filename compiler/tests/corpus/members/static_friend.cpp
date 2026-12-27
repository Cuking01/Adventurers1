#include <type_traits>

struct Base {
    static constexpr int bias = 3;
    static constexpr int apply(int n) { return 2 * n; }
};
class Guard : private Base {
    static constexpr int extra = 5;
    int value = 7;

    friend constexpr int score(int);
    friend int inspect(const Guard&);
};
constexpr int score(int n) {
    auto fn = &Guard::apply;
    return fn(n) + Guard::bias + Guard::extra;
}
int inspect(const Guard& g) {
    static_assert(std::is_same_v<decltype(Guard::extra), const int>);
    static_assert(std::is_same_v<decltype(Guard::value), int>);
    auto read = [&g] { return g.value + Guard::bias; };
    return read();
}
template <class T, class = void> struct CanRead : std::false_type {};
template <class T> struct CanRead<T, std::void_t<decltype(&T::bias)>> : std::true_type {};
static_assert(CanRead<Base>::value && !CanRead<Guard>::value);
static_assert(score(4) == 16);

int main() {
    return score(5) + inspect(Guard{});
}
