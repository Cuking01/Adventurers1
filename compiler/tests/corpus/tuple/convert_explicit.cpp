#include <tuple>
#include <type_traits>
#include <utility>

struct Price {
    int value;
    explicit constexpr Price(int n) : value(n) {}
};
using Pair = std::pair<int, int>;
using Quote = std::pair<Price, int>;
using Prices = std::tuple<int, Price>;
using Number = std::tuple<int>;
struct Packed {
    int value;
    constexpr Packed(int n) : value(n) {}
    constexpr Packed(Number n) : value(100 + std::get<0>(n)) {}
};

static_assert(std::is_constructible_v<Quote, Pair> && !std::is_convertible_v<Pair, Quote>);
static_assert(std::is_constructible_v<Prices, const Pair&> && !std::is_convertible_v<const Pair&, Prices>);
static_assert(!std::is_assignable_v<Quote&, Pair> && !std::is_assignable_v<Prices&, Pair>);
static_assert(!std::is_convertible_v<Number, std::tuple<Price>>);
static_assert(std::is_constructible_v<std::tuple<Price>, Number>);

constexpr int verify() {
    const Pair source{1, 3};
    Quote q(source);
    Prices p(source);
    std::tuple<Packed> wrapped(Number{8});
    std::tuple<Price> unpacked(Number{4});
    return q.first.value + std::get<1>(p).value + std::get<0>(wrapped).value + std::get<0>(unpacked).value;
}
static_assert(verify() == 116);
int main() { return verify(); }
