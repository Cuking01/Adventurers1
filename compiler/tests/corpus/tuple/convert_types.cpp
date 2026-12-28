#include <tuple>
#include <type_traits>
#include <utility>

using Pair = std::pair<int, int>;
using Two = std::tuple<int, int>;
using View = std::tuple<int&, int&>;
using Links = std::pair<int&, int&>;

static_assert(!std::is_assignable_v<std::pair<const int, int>&, Pair>);
static_assert(!std::is_assignable_v<std::tuple<const int, int>&, Two>);
static_assert(!std::is_assignable_v<std::tuple<int>&, Pair>);
static_assert(!std::is_assignable_v<Two&, std::tuple<int, int, int>>);
static_assert(!std::is_assignable_v<Two&, std::pair<int, int*>>);
static_assert(!std::is_constructible_v<Two, std::tuple<int>>);
static_assert(!std::is_constructible_v<std::pair<int, double>, std::pair<int*, int>>);
static_assert(std::is_assignable_v<View&, std::pair<int, char>>);
static_assert(std::is_assignable_v<Links&, std::pair<int, char>>);

// C++17 pair and tuple converters see an owning lvalue as const. A const
// wrapper around references still exposes the referenced objects.
static_assert(!std::is_constructible_v<Links, Pair&>);
static_assert(!std::is_constructible_v<View, Pair&>);
static_assert(!std::is_constructible_v<View, Two&>);
static_assert(std::is_constructible_v<View, const Links&>);

int main() {
    int a = 1, b = 2;
    const Links links{a, b};
    View writable(links);
    writable = std::pair<unsigned, int>{7, 6};
    Links out{b, a};
    out = std::pair<double, unsigned>{3.0, 4};
    return std::get<0>(writable) * 10 + std::get<1>(writable);
}
