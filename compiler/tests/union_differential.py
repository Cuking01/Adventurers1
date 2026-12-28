#!/usr/bin/env python3
"""Compare seeded C++17 strategies that switch and copy active union members.

Use --seed N --emit to reproduce a single input. The common runner builds
native batches with UBSan, then compares every decision against all VM levels.
"""
from __future__ import annotations

import random
from string import Template

from strategy_differential import main


HEADER = Template("""using U = unsigned long long;
using Rate = U (*)(U, U);
U turn, state = $initial;
U pool[] = {3, 5, 7, 11};
U unused(U x, U y) { return x + y; }
U first(U x, U y) { return (x ^ y) * $factor; }
U second(U x, U y) { return x + y * $gain; }
struct Pair { U low, high; };
union Payload {
    U value;
    U row[$width];
    Pair pair;
    Rate rate;
    U* address;
    double weight;
};
struct Offer { U tag; Payload data; U bias; };
""")

# Each built-in assignment below starts the lifetime of the named member.
# Initialize every element used later, including in the array case. Copies
# always use the language's implicit copy operations, never type punning.
RECORDS = Template("""
void update(Offer& out, U tag, U x) {
    out.tag = tag;
    out.bias = x ^ $odd;
    switch (tag) {
    case 0: out.data.value = x; break;
    case 1:
        out.data.pair.low = x + $gain;
        out.data.pair.high = x * $factor;
        break;
    case 2:
        for (U i = 0; i < $width; ++i) out.data.row[i] = i * $gain + x;
        break;
    case 3: out.data.rate = x & 1 ? first : second; break;
    case 4: out.data.address = &pool[x % 4]; break;
    case 5: out.data.weight = double(x & 65535) * 0.25; break;
    }
}
U score(const Offer& item, U x) {
    const Payload& v = item.data;
    switch (item.tag) {
    case 0: return v.value + x;
    case 1: return v.pair.low * x + v.pair.high;
    case 2: return v.row[x % $width] ^ v.row[$last];
    case 3: return v.rate(x, item.bias);
    case 4: return *v.address + x;
    default: return U(v.weight * 4.0) ^ item.bias;
    }
}
Offer prepare(U x, U tag) {
    Offer o{0, {x}, 0};
    update(o, tag, x);
    return o;
}
""")

VARIANTS = (
    # No address escapes. The implicit copies transfer raw words even when
    # a later operation expects a different SSA type for the same cell.
    """
    Payload source{x}, saved = source;
    source.weight = double(x & 65535) * 0.5;
    if (t & 1) source.weight += 1.0;
    Payload copy = source;
    source.value = x + $gain;
    state = saved.value ^ (U(copy.weight * 2.0) + source.value);
""",
    """
    Payload source{x};
    source.rate = x & 1 ? first : second;
    Payload copy = source;
    source.address = &pool[t % 4];
    Payload pointer = source;
    *pointer.address += copy.rate(x, t);
    source.value = *source.address;
    state = source.value + copy.rate(t, x);
""",
    """
    Offer a = prepare(x, t % 6);
    Offer b = a;
    update(a, (t + 1) % 6, x + t);
    Offer c = b;
    b = a;
    state = score(c, x) * $factor + score(b, t);
""",
    """
    static Offer slots[3] = {{0, {2}, 3}, {0, {5}, 7}, {0, {11}, 13}};
    Offer& from = slots[t % 3];
    Offer& to = slots[x % 3];
    Offer saved = from;
    to = from;
    update(from, t % 6, x);
    state = score(to, t) ^ score(saved, x) ^ score(from, t + x);
""",
    """
    Offer choices[2] = {prepare(x, t % 6), prepare(t, (t + 3) % 6)};
    Offer saved = choices[x & 1];
    choices[t & 1] = saved;
    update(choices[(x >> 4) & 1], (t + 1) % 6, x);
    state = score(choices[0], x) + score(choices[1], t) + score(saved, x);
""",
    """
    Offer one = prepare(x, 2);
    Offer old = one;
    one.data.row[t % $width] += $odd;
    Offer modified = one;
    update(one, t % 6, x);
    state = score(old, t) + score(modified, t) * $gain + score(one, x);
""",
    # Different incoming types share a loop-carried word. All float
    # operations here are exact binary scalings of small integers.
    """
    Payload a{x};
    U tag = t & 1;
    if (tag) a.weight = double(x & 65535) * 0.25;
    Payload saved = a;
    for (U i = 0; i < 5; ++i) {
        U n = tag ? U(a.weight * 4.0) : a.value;
        tag = (n ^ i) & 1;
        if (tag) a.weight = double((n ^ x) & 65535) * 0.25;
        else a.value = n * $factor + i + $gain;
    }
    U bonus = (t & 1) ? U(saved.weight * 4.0) : saved.value;
    state = bonus + (tag ? U(a.weight * 4.0) : a.value);
""",
    # Keep symbolic code and data addresses live across implicit copies,
    # including when pruning one of the otherwise unused functions.
    """
    Payload a{x}, candidate{x};
    a.rate = (t & 1) ? first : second;
    Payload saved = a;
    candidate.address = &pool[t % 4];
    a = candidate;
    candidate.value = $odd;
    U award = saved.rate == first ? $gain : candidate.value;
    state = (a.address == &pool[2] ? x * $factor : x) + award;
""",
    # A constant trip count and two data words enter the inner loop
    # together, putting pressure on the parallel copies at its entry.
    """
    Payload left{x}, right{t};
    U total = t;
    for (U i = 0; i < 8; ++i) {
        U hint = x * $factor + total;
        if ((x ^ i) & 1) {
            left.weight = double((hint + t * i) & 65535) * 0.125;
            right.weight = double((x ^ total) & 65535) * 0.125;
            for (U j = 0; j < 3; ++j) {
                left.weight += right.weight * 0.25;
                right.weight += 1.0;
            }
            total += U(left.weight * 8.0) + U(right.weight * 8.0);
        } else {
            left.value = x + i;
            right.value = hint;
            total += left.value + right.value;
        }
        x += total;
    }
    state = x ^ total;
""",
)


def generate(seed: int) -> str:
    rng = random.Random(seed)
    variant = seed % len(VARIANTS)
    width = rng.choice((33, 40, 47)) if variant == 5 else rng.randrange(2, 8)
    settings = dict(width=width, last=width - 1, initial=f"{rng.getrandbits(64)}ULL",
                    factor=f"{rng.randrange(3, 256, 2)}ULL", gain=f"{rng.randrange(1, 512)}ULL",
                    odd=f"{rng.getrandbits(64) | 1}ULL")
    helpers = RECORDS.substitute(settings) if 2 <= variant <= 5 else ""
    body = Template(VARIANTS[variant]).substitute(settings)
    finish = "    return state;" if variant in (6, 8) else """    pool[t % 4] += state;
    return state ^ pool[x % 4];"""
    return HEADER.substitute(settings) + helpers + """
U decide() {
    U t = ++turn;
    U x = state + t;
""" + body + finish + """
}
"""


if __name__ == "__main__":
    raise SystemExit(main(generate, default_count=16, description=__doc__))
