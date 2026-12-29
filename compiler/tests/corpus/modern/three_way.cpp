#include <compare>
#include <limits>
#include <type_traits>

using S = std::strong_ordering;
using P = std::partial_ordering;
enum class Action { wait, cast };

static_assert((3 <=> 3) == S::equal && (4 <=> 3) == S::greater);
static_assert((false <=> true) == S::less);
static_assert((Action::wait <=> Action::cast) < 0);
static_assert((3 <=> 2 << 1) < 0);
static_assert(std::is_same_v<decltype(0.0 <=> 0.0), P>);
static_assert(std::is_same_v<std::compare_three_way_result_t<unsigned>, S>);
static_assert(std::is_same_v<std::compare_three_way_result_t<double>, P>);
static_assert((0 <=> S::greater) == S::less);
static_assert((P::unordered <=> 0) == P::unordered);
static_assert((0 <=> P::unordered) == P::unordered);
constexpr int slots[] = {1, 2, 3};
static_assert((&slots[1] <=> &slots[2]) < 0);

int calls;
int next(int x) { ++calls; return x; }
int main() {
    double nan = std::numeric_limits<double>::quiet_NaN();
    auto unknown = nan <=> 2.0;
    if (unknown != P::unordered || unknown < 0 || unknown > 0 || unknown == 0) return 1;
    if ((-0.0 <=> 0.0) != P::equivalent || (1.0 <=> 0.0) <= 0) return 2;
    if (std::compare_three_way{}(5, 4) != S::greater) return 3;
    if ((next(4) <=> next(9)) != S::less) return 4;
    return 40 + calls;
}
