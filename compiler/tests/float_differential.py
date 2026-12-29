#!/usr/bin/env python3
"""Compare binary64 decisions bit for bit with Python, native C++17 and advcc.

Only quiet NaNs are supplied, for copies, comparisons and classification.
Arithmetic uses finite inputs below 2^256 and nonzero divisors. No native
exception mode, signaling NaN propagation or overflowing conversion is assumed.
"""
from __future__ import annotations

import math
from string import Template
import struct

from strategy_differential import main

MASK = (1 << 64) - 1
FACTOR = 6364136223846793005
OFFSET = 1442695040888963407


def bits(x: float) -> int:
    return struct.unpack("<Q", struct.pack("<d", x))[0]


def value(word: int) -> float:
    return struct.unpack("<d", struct.pack("<Q", word))[0]


# The first pair makes (a*b)-1 round to zero, while fma would give -2^-54.
EDGES = (
    bits(1 + 2**-27), bits(1 - 2**-27), 0, 1 << 63,
    1, (1 << 63) | 1, 0x000fffffffffffff, 0x0010000000000000,
    0x800fffffffffffff, 0x8010000000000000, bits(0.5) - 1, bits(-0.5) - 1,
    bits(0.5), bits(-0.5), bits(0.5) + 1, bits(-0.5) + 1,
    bits(1.5), bits(-1.5), bits(2**52 - 0.5), bits(-(2**52 - 0.5)),
    bits(2**52), bits(-2**52), bits(1.0), bits(-1.0),
    0x7fefffffffffffff, 0xffefffffffffffff, bits(math.inf), bits(-math.inf),
    0x7ff8000000000321, bits(-2.0), 0xfff8000000000123, bits(2.0),
)


def rounded(x: float, op) -> float:
    # Python's integer-valued operations drop the sign of zero.
    return math.copysign(float(abs(op(x))), x)


def away(x: float) -> float:
    fraction, whole = math.modf(abs(x))
    return math.copysign(whole + (fraction >= 0.5), x)


# Each expression yields one word. Compare both the named and negated
# comparisons: !(x < y) includes unordered operands, x >= y excludes them.
OPS = (
    ("word(a * b - 1.0)", lambda t: bits(t.a * t.b - 1)),
    ("word(a * b + c)", lambda t: bits(t.a * t.b + t.c)),
    ("word(c - a * b)", lambda t: bits(t.c - t.a * t.b)),
    ("word(a + 0.0)", lambda t: bits(t.a + 0.0)),
    ("word(0.0 - a)", lambda t: bits(0.0 - t.a)),
    ("word(a * 0.0)", lambda t: bits(t.a * 0.0)),
    ("word(a - -b)", lambda t: bits(t.a - -t.b)),
    ("word((-a) * (-b))", lambda t: bits((-t.a) * (-t.b))),
    ("word(a / (1.0 + absolute(b)))", lambda t: bits(t.a / (1.0 + abs(t.b)))),
    ("word(a / -2.0)", lambda t: bits(t.a / -2.0)),
    ("word(root(absolute(a)))", lambda t: bits(math.sqrt(abs(t.a)))),
    ("word(truncate(a))", lambda t: bits(rounded(t.a, math.trunc))),
    ("word(down(a))", lambda t: bits(rounded(t.a, math.floor))),
    ("word(up(a))", lambda t: bits(rounded(t.a, math.ceil))),
    ("word(nearest(a))", lambda t: bits(away(t.a))),
    ("word(double(s))", lambda t: bits(float(t.s))),
    ("word(x < y ? x : y)", lambda t: bits(t.x if t.x < t.y else t.y)),
    ("word(x >= y ? x : y)", lambda t: bits(t.x if t.x >= t.y else t.y)),
    ("word(!(x < y) ? x : y)", lambda t: bits(t.x if not (t.x < t.y) else t.y)),
    ("word(!(x >= y) ? x : y)", lambda t: bits(t.x if not (t.x >= t.y) else t.y)),
    ("word(x == y ? x : -y)", lambda t: bits(t.x if t.x == t.y else -t.y)),
    ("word(x != y ? -x : y)", lambda t: bits(-t.x if t.x != t.y else t.y)),
    ("word(x < 0.0 ? -x : x)", lambda t: bits(-t.x if t.x < 0 else t.x)),
    ("word(absolute(x))", lambda t: bits(abs(t.x))),
    ("U(finite(x)) + 2ULL * infinite(y) + 4ULL * unordered(y)",
     lambda t: math.isfinite(t.x) + 2 * math.isinf(t.y) + 4 * math.isnan(t.y)),
    ("s + (x < y) - (x > y)", lambda t: t.s + (t.x < t.y) - (t.x > t.y)),
    ("s - (x <= y && y <= x)", lambda t: t.s - (t.x <= t.y and t.y <= t.x)),
    ("s + (x > y || x < y)", lambda t: t.s + (t.x > t.y or t.x < t.y)),
    ("word(x == x ? x : y)", lambda t: bits(t.x if t.x == t.x else t.y)),
    ("word((x <= y || x > y) ? c : x)", lambda t: bits(t.c if t.x <= t.y or t.x > t.y else t.x)),
    ("word((a + b) - a)", lambda t: bits((t.a + t.b) - t.a)),
    ("word(a * 0.5 + b * 0.5)", lambda t: bits(t.a * 0.5 + t.b * 0.5)),
)


class Turn:
    def __init__(self, i: int, state: int):
        self.s = state
        # Outside the edge table produce finite values with varied exponents.
        self.x = value(EDGES[i] if i < len(EDGES) else state & 0xffefffffffffffff)
        self.y = value(EDGES[i ^ 1] if i < len(EDGES) else (state * FACTOR) & 0xffefffffffffffff)
        self.a = self.x if abs(self.x) < 2**256 else 0.0
        self.b = self.y if abs(self.y) < 2**256 else -0.0
        self.c = float(state & 65535) - 32768.5


def operations(seed: int):
    # Each aligned block of eight seeds covers all 32 operations.
    stride = 2 * (seed // 8 % 16) + 1
    start = seed // 128 + seed % 8 * 4
    return [OPS[(start + j * stride) % len(OPS)] for j in range(4)]


def reference(seed: int, turns: int) -> list[int]:
    state = seed & MASK
    ops = operations(seed)
    results = []
    for index in range(turns):
        state = (state * FACTOR + OFFSET) & MASK
        turn = Turn(index // 4, state)
        # Keep all 64 bits of one result. In a multiply-add checksum two
        # errors differing only in the sign bit could cancel each other.
        results.append(ops[index % 4][1](turn) & MASK)
    return results


PROGRAM = Template("""\
// binary64 seed $seed
using U = unsigned long long;
#ifdef __ADVCC__
U word(double x) { return __adv_bit_cast(U{}, x); }
double real(U x) { return __adv_bit_cast(double{}, x); }
#define FP_INTRINSIC(name) __adv_ ## name
#else
U word(double x) { return __builtin_bit_cast(U, x); }
double real(U x) { return __builtin_bit_cast(double, x); }
#define FP_INTRINSIC(name) __builtin_ ## name
#endif
double absolute(double x) { return FP_INTRINSIC(fabs)(x); }
double root(double x) { return FP_INTRINSIC(sqrt)(x); }
double truncate(double x) { return FP_INTRINSIC(trunc)(x); }
double down(double x) { return FP_INTRINSIC(floor)(x); }
double up(double x) { return FP_INTRINSIC(ceil)(x); }
double nearest(double x) { return FP_INTRINSIC(round)(x); }
bool finite(double x) { return FP_INTRINSIC(isfinite)(x); }
bool infinite(double x) { return FP_INTRINSIC(isinf)(x); }
bool unordered(double x) { return FP_INTRINSIC(isnan)(x); }
#undef FP_INTRINSIC

U edges[] = {$edges};
U counter = 0, state = $initial;
U decide() {
    U index = counter++;
    U i = index / 4;
    state = state * $factor + $offset;
    U s = state;
    double x = real(i < $count ? edges[i] : (s & 0xffefffffffffffffULL));
    double y = real(i < $count ? edges[i ^ 1] : (s * $factor & 0xffefffffffffffffULL));
    double a = absolute(x) < 0x1p256 ? x : 0.0;
    double b = absolute(y) < 0x1p256 ? y : -0.0;
    double c = double(s & 65535ULL) - 32768.5;
$steps
}
""")


def generate(seed: int) -> str:
    factor = f"{FACTOR}ULL"
    return PROGRAM.substitute(seed=seed, initial=f"{seed & MASK}ULL", factor=factor,
                              offset=f"{OFFSET}ULL", count=len(EDGES),
                              edges=", ".join(f"0x{x:016x}ULL" for x in EDGES),
                              steps="\n".join("    " + (f"if (index % 4 == {j}) " if j < 3 else "")
                                              + f"return {op};"
                                              for j, (op, _) in enumerate(operations(seed))))


if __name__ == "__main__":
    raise SystemExit(main(generate, default_count=8, default_inputs=256, description=__doc__, oracle=reference))
