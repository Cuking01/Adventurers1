#include <compare>
#include <type_traits>

using S = std::strong_ordering;
using W = std::weak_ordering;
using P = std::partial_ordering;
static_assert(std::is_same_v<std::common_comparison_category_t<>, S>);
static_assert(std::is_same_v<std::common_comparison_category_t<W, S>, W>);
static_assert(std::is_same_v<std::common_comparison_category_t<W, P>, P>);
static_assert(std::is_same_v<std::common_comparison_category_t<int>, void>);
static_assert(S::less < 0 && S::greater > 0);
static_assert(W::equivalent == 0 && S::equal == S::equivalent);
static_assert(0 > S::less && 0 < W::greater && 0 == P::equivalent);
static_assert(!(P::unordered >= 0) && !(P::unordered <= 0));
static_assert(std::is_neq(P::unordered) && !std::is_eq(P::unordered));
static_assert(std::is_lt(S::less) && std::is_gteq(W::equivalent));
int main() {
    W a = S::greater;
    P b = a;
    P c = S::less;
    if (b <= 0 || c >= 0) return 1;
    return 42;
}
