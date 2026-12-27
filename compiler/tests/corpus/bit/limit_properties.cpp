#include <bit>
#include <cstdint>
#include <limits>

using S = std::numeric_limits<const std::int64_t>;
using U = std::numeric_limits<std::uint64_t>;
using B = std::numeric_limits<const bool>;
using F = std::numeric_limits<const double>;
struct Target {};

static_assert(!std::numeric_limits<Target>::is_specialized);
static_assert(S::is_specialized && U::is_specialized && B::is_bounded && F::is_specialized);
static_assert(S::digits10 == 18 && U::digits10 == 19 && B::digits10 == 0);
static_assert(S::radix == 2 && U::max_digits10 == 0 && B::digits == 1);
static_assert(S::is_signed && !U::is_signed && !B::is_signed);
static_assert(!S::has_quiet_NaN && !U::has_infinity && !B::round_error());
static_assert(S::denorm_min() == 0 && U::epsilon() == 0 && B::max());
static_assert(F::has_infinity && F::has_quiet_NaN && F::is_bounded);
static_assert(F::min_exponent == -1021 && F::max_exponent == 1024);
static_assert(F::min_exponent10 == -307 && F::max_exponent10 == 308);
static_assert(F::digits10 == 15 && F::max_digits10 == 17);
static_assert(F::denorm_min() == F::min() * F::epsilon());
static_assert(F::round_error() == 0.5);

int main() {
    auto low = F::denorm_min();
    if (std::bit_cast<std::uint64_t>(low) != 1) return 0;
    return S::digits10 + F::digits + int(low == F::min() * F::epsilon());
}
