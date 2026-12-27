#pragma once
#include "vm.hpp"
#include <cfenv>
#include <cmath>
#include <limits>
#include <stdexcept>
#if defined(__x86_64__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

namespace adventure::vm::detail {
static_assert(sizeof(double) == sizeof(Word) && std::numeric_limits<double>::is_iec559);

// A decision can run on a thread previously used by the renderer or a host callback.
class Environment {
    std::fenv_t saved_;
#if defined(__x86_64__) || defined(_M_X64)
    unsigned mxcsr_ = _mm_getcsr();
#elif defined(__aarch64__) && !defined(_MSC_VER)
    Word fpcr_;
#endif
  public:
    Environment() {
#if defined(__aarch64__) && !defined(_MSC_VER)
        asm volatile("mrs %0, fpcr" : "=r"(fpcr_));
#endif
        if (std::fegetenv(&saved_)) throw std::runtime_error("cannot read FP environment");
        if (std::fesetenv(FE_DFL_ENV)) {
            restore();
            throw std::runtime_error("cannot set FP environment");
        }
#if defined(__x86_64__) || defined(_M_X64)
        _mm_setcsr(0x1f80); // nearest even, masked exceptions, no FTZ/DAZ
#elif defined(__aarch64__) && !defined(_MSC_VER)
        asm volatile("msr fpcr, xzr" ::: "memory");
#endif
    }
    ~Environment() { restore(); }

  private:
    void restore() {
        std::fesetenv(&saved_);
#if defined(__x86_64__) || defined(_M_X64)
        _mm_setcsr(mxcsr_);
#elif defined(__aarch64__) && !defined(_MSC_VER)
        asm volatile("msr fpcr, %0" ::"r"(fpcr_) : "memory");
#endif
    }
};

constexpr Word sign = Word{1} << 63;
constexpr Word infinity = 0x7ff0000000000000;
constexpr Word quiet = Word{1} << 51;
constexpr Word canonicalNaN = infinity | quiet;
constexpr bool nanBits(Word bits) { return (bits & ~sign) > infinity; }
inline double real(Word bits) { return std::bit_cast<double>(bits); }
inline Word rounded(double value) {
    const auto bits = std::bit_cast<Word>(value);
    return nanBits(bits) ? canonicalNaN : bits;
}

inline Word minmax(Word x, Word y, bool minimum) {
    if (nanBits(x)) return nanBits(y) ? canonicalNaN : y;
    if (nanBits(y)) return x;
    if (real(x) == real(y)) return minimum ? x | y : x & y;
    return (real(x) < real(y)) == minimum ? x : y;
}

inline Word classification(Word x) {
    const auto magnitude = x & ~sign;
    const bool negative = x & sign;
    if (magnitude > infinity) return x & quiet ? 512 : 256;
    if (magnitude == infinity) return negative ? 1 : 128;
    if (!magnitude) return negative ? 8 : 16;
    if (magnitude < (Word{1} << 52)) return negative ? 4 : 32;
    return negative ? 2 : 64;
}
} // namespace adventure::vm::detail
