#!/usr/bin/env python3
"""Check binary64 fmod against exact integer arithmetic and native libm.

For one seed in sixteen the first decisions visit an entire Cartesian
product of edge cases. Other inputs include very distant exponents, nearly
equal magnitudes, subnormals, integral values and random 64-bit patterns.
"""

from __future__ import annotations

from string import Template

from float_differential import FACTOR, MASK, OFFSET, bits, value
from strategy_differential import main

SIGN = 1 << 63
INF = 0x7ff0000000000000
NAN = 0x7ff8000000000000
EDGES = (
    0, SIGN, 1, SIGN | 1, 3, (1 << 52) - 1, 1 << 52, SIGN | (1 << 52),
    52 << 52, 53 << 52, bits(0.25), bits(-0.5), bits(0.1), bits(0.5) - 1,
    bits(1.0), bits(-1.0), bits(3.0), bits(-3.0), bits(2**52) - 1, bits(2**53),
    bits(2**63), bits(2**64) - 1, bits(2**64), bits(2**64) + 1,
    bits(2**100), bits(2**100) + 1, INF - 1, SIGN | (INF - 1),
    INF, SIGN | INF, NAN | 123, SIGN | NAN | 456,
)


def remainder(x: int, y: int) -> int:
    ax, ay = x & ~SIGN, y & ~SIGN
    if ax >= INF or ay > INF or ay == 0:
        return NAN
    if ay == INF:
        return x
    # Denominators are powers of two. Express both magnitudes in units of
    # the smaller step, take the integer remainder, then restore the sign.
    p, u = value(ax).as_integer_ratio()
    q, v = value(ay).as_integer_ratio()
    scale = max(u, v)
    residue = (p * (scale // u)) % (q * (scale // v))
    return (x & SIGN) | bits(residue / scale)


def reference(seed: int, count: int) -> list[int]:
    state = seed & MASK
    result = []
    for i in range(count):
        if seed % 16 == 0 and i < len(EDGES)**2:
            x, y = EDGES[i // len(EDGES)], EDGES[i % len(EDGES)]
        else:
            x = state = (state * FACTOR + OFFSET) & MASK
            y = state = (state * FACTOR + OFFSET) & MASK
            if i % 8 == 0:
                y &= ~INF
            elif i % 8 == 1:
                y = (x & INF) | (y & ~INF)
            elif i % 8 == 2:
                x, y = bits(x >> 12), bits(y >> 36)
            elif i % 8 == 3:
                y = EDGES[y >> 59]
            elif i % 8 == 4:
                x, y = (x & ~INF) | (2046 << 52), (y & ~INF) | (1 << 52)
        result.append(remainder(x, y))
    return result


PROGRAM = Template("""\
// binary64 remainder, seed $seed
#ifdef __ADVCC__
#include <cmath>
#endif
using U = unsigned long long;
U edges[] = { $edges };
U serial = 0, state = $initial;
U draw() { return state = state * $factor + $offset; }
U asBits(double x) {
#ifdef __ADVCC__
    return std::bit_cast<U>(x);
#else
    return __builtin_bit_cast(U, x);
#endif
}
U decide() {
    U i = serial++;
    U x, y;
    constexpr U exponent = 0x7ff0000000000000ULL;
    if (i < $pairs) {
        x = edges[i / 32];
        y = edges[i % 32];
    } else {
        x = draw();
        y = draw();
        if (i % 8 == 0) y &= ~exponent;
        if (i % 8 == 1) y = (x & exponent) | (y & ~exponent);
        if (i % 8 == 2) {
            x = asBits(static_cast<double>(x >> 12));
            y = asBits(static_cast<double>(y >> 36));
        }
        if (i % 8 == 3) y = edges[y >> 59];
        if (i % 8 == 4) {
            x = (x & ~exponent) | (2046ULL << 52);
            y = (y & ~exponent) | (1ULL << 52);
        }
    }
#ifdef __ADVCC__
    return asBits(std::fmod(std::bit_cast<double>(x), std::bit_cast<double>(y)));
#else
    // Avoid depending on libm's domain-error handling and NaN payload policy.
    U ax = x & ~(1ULL << 63), ay = y & ~(1ULL << 63);
    if (ax >= exponent || ay > exponent || !ay) return 0x7ff8000000000000ULL;
    return asBits(__builtin_fmod(__builtin_bit_cast(double, x), __builtin_bit_cast(double, y)));
#endif
}
""")


def generate(seed: int) -> str:
    assert len(EDGES) == 32
    return PROGRAM.substitute(seed=seed, initial=f"{seed & MASK}ULL", factor=f"{FACTOR}ULL",
                              offset=f"{OFFSET}ULL", pairs=len(EDGES)**2 if seed % 16 == 0 else 0,
                              edges=", ".join(f"0x{x:016x}ULL" for x in EDGES))


if __name__ == "__main__":
    raise SystemExit(main(generate, default_count=4, default_inputs=2048,
                          description=__doc__, oracle=reference))
