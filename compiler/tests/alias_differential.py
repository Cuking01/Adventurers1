#!/usr/bin/env python3
"""Compare seeded C++17 decisions with interacting aliases and callbacks.

Run with --seed N --emit to see one generated program. Reuses the native
UBSan runners and VM checks from strategy_differential.py.
"""
from __future__ import annotations

import random
from string import Template

from strategy_differential import main


# Pointer arithmetic stays within one array, including its one-past value.
# Only addresses of the global array can persist between decisions.
PROGRAM = Template("""\
// alias seed $seed, variant $variant
using U = unsigned long long;
U turn = 0, history = $initial, trace = $start;
U reserve[$width]{};
U* focus = reserve;

U add(U* p, U& q, U x) {
    *p = $update;
    trace = (trace + q) * $factor;
    q ^= trace + x;
    return *p;
}
U swap(U* p, U& q, U x) {
    U old = *p, saved = q;
    q = x + old;
    *p = saved;
    focus = reserve + ((x ^ old) % $width);
    *focus += q;
    return *p ^ trace;
}
using Action = U (*)(U*, U&, U);
$definitions

template<class Visit>
U review(U* first, U* other, Visit visit, U state) {
    U result = state;
    for (U i = 0; i < $width; ++i) {
        U* row = $outer;
        U* slot = row + i;
        U& shared = other[$index];
        U count = 1ULL + (result ^ shared) % $width;
        for (U j = 0; j < count; ++j) {
            U* p = $pointer;
            U& q = $reference;
            U before = *p, previous = q;
$effects            if ($skip) continue;
            U gain = $gain;
            U now = *p;
            if ($stop) return result ^ now ^ gain ^ *focus;
            result = $mix;
            if ($leave) break;
            *slot = shared + gain;
        }
        if (result & $bit) *slot ^= trace;
        else shared = *slot + result;
    }
    return result;
}

U decide() {
    U state = history ^ (turn++ * $multiplier);
    U scratch[$width]{};
    for (U i = 0; i < $width; ++i) {
        scratch[i] = (state >> (i * 8ULL)) + trace;
        reserve[i] ^= scratch[i] * (i + 3ULL);
    }
    U* other = (state & $flag) ? scratch : reserve;
$decision
    for (U k = 0; k < $width; ++k)
        result = (result + scratch[k]) * $factor ^ reserve[k];
    history = result ^ *focus ^ trace;
    return history;
}
""")


VARIANTS = (
    ("direct", "", "    U result = review(scratch, other, add, state);"),
    ("indirect", "", """\
    Action table[2] = {swap, add};
    U result = review(reserve, other, table[(state >> 8) & 1ULL], state);"""),
    ("switch", "", """\
    Action active = swap;
    auto next = [&active](U* p, U& q, U x) {
        U cost = active(p, q, x);
        if (q & 8ULL) active = add;
        else if (cost & 1ULL) active = swap;
        return cost;
    };
    U result = review(scratch, other, next, state);"""),
    ("global", "", """\
    auto next = [](U* p, U& q, U x) {
        U* saved = focus;
        U cost = swap(p, q, x);
        *saved ^= *focus + cost;
        return q;
    };
    U result = review(reserve, other, next, state);"""),
    ("overlap", "", """\
    auto next = [other, &scratch](U* p, U& q, U x) {
        U pos = x % $width;
        U left = add(p, other[pos], x);
        U right = swap(scratch + pos, q, left);
        return left + right;
    };
    U result = review(other, scratch, next, state);"""),
    ("destructor", """
struct Apply {
    U* first;
    U& second;
    ~Apply() { *first += second; trace ^= *first; }
};
""", """\
    auto next = [](U* p, U& q, U x) {
        Apply effect{p, q};
        if (x & 1ULL) return swap(p, q, x);
        return add(p, q, x);
    };
    U result = review(scratch, other, next, state);"""),
    ("table", "", """\
    U* positions[3] = {scratch, other, reserve};
    auto next = [&positions](U* p, U& q, U x) {
        U a = x % 3ULL, b = q % 3ULL;
        U* old = positions[a];
        positions[a] = positions[b];
        positions[b] = old;
        *p += *old;
        return swap(positions[a], q, x);
    };
    U result = review(reserve, other, next, state);"""),
    ("mutable", "", """\
    auto next = [head = other](U* p, U& q, U x) mutable {
        U old = *head;
        head = p;
        *head = q + old;
        if (x & 32ULL) head = &q;
        return add(head, *p, x);
    };
    U result = review(scratch, other, next, state);"""),
    ("matrix", "", """\
    U table[2][3] = {{trace, state, scratch[0]}, {2, reserve[0], 5}};
    U (*row)[3] = table;
    auto next = [row](U* p, U& q, U x) {
        U (&slots)[3] = row[q & 1ULL];
        U old = slots[x % 3ULL];
        U cost = add(p, slots[q % 3ULL], x);
        q ^= old;
        return slots[*p % 3ULL] ^ cost;
    };
    U result = review(reserve, other, next, state);"""),
    ("array_pointer", "", """\
    using Row = U[$width];
    Row* rows[2] = {&scratch, &reserve};
    auto next = [&rows](U* p, U& q, U x) {
        Row& r = *rows[x & 1ULL];
        U before = q;
        r[0] ^= before;
        U price = swap(p, r[q % $width], x);
        return q + price;
    };
    U result = review(other, reserve, next, state);"""),
    ("arithmetic", "", """\
    auto next = [other](U* p, U& q, U x) {
        U* end = other + $width;
        U* dst = end - (1ULL + x % $width);
        U old = U(end - dst);
        U cost = add(dst, q, x);
        if (dst > other) *p ^= dst[-1];
        else *p += dst[1];
        return cost + old;
    };
    U result = review(other, scratch, next, state);"""),
    ("record", """
struct Field {
    U* p;
    U& q;
    U score(U x) { return add(p, q, x); }
    U change(U x) { return swap(p, q, x); }
};
""", """\
    using Step = U (Field::*)(U);
    Step actions[2] = {&Field::score, &Field::change};
    auto next = [&actions](U* p, U& q, U x) {
        Field f{p, q};
        Step act = actions[x & 1ULL];
        return (f.*act)(x);
    };
    U result = review(reserve, other, next, state);"""),
    ("evolving", """
Action pending = add;
U choose(U* p, U& q, U x) {
    U score = pending(p, q, x);
    pending = (*p & 2ULL) ? add : swap;
    return q + score;
}
""", """\
    U result = review(other, scratch, choose, state);"""),
    ("row_alias", "", """\
    auto next = [other](U* p, U& q, U x) {
        U& head = *other;
        U& watched = (x & 1ULL) ? *p : head;
        U before = watched;
        if (p == &q) head += *p;
        else q ^= x;
        U cost = swap(&watched, q, x);
        return before + *p + head + cost;
    };
    U result = review(other, reserve, next, state);"""),
    ("local", "", """\
    auto next = [](U* p, U& q, U x) {
        U previous[2] = {*p, q};
        const U* probe = previous + (x & 1ULL);
        U cost = add(p, q, x);
        previous[0] += q;
        previous[1] ^= *p;
        return *probe + cost;
    };
    U result = review(scratch, other, next, state);"""),
    ("dispatch", """
struct Step { virtual U apply(U*, U&, U) = 0; };
struct First : Step {
    U apply(U* p, U& q, U x) override { return add(p, q, x); }
};
struct Second : Step {
    U apply(U* p, U& q, U x) override { return swap(p, q, x); }
};
""", """\
    First a;
    Second b;
    Step* entries[2] = {&a, &b};
    auto next = [&entries](U* p, U& q, U x) {
        return entries[(q ^ x) & 1ULL]->apply(p, q, x);
    };
    U result = review(scratch, other, next, state);"""),
)


def conditions(rng: random.Random) -> dict[str, str]:
    terms = ("state", "trace", "*p", "*focus", "shared", "q", "i", "j", "*slot", "before",
             "previous", "result", "other[j]", "first[i]", "reserve[i]", "row[i]", "*row")
    choose = rng.choice

    def expr(depth: int) -> str:
        if not depth or rng.randrange(4) == 0:
            return choose((*terms, f"{rng.getrandbits(64)}ULL"))
        op = choose(("^", "*", "+", "-", "&", "|", "%", "<<", ">>"))
        left, right = expr(depth - 1), expr(depth - 1)
        if op == "%":
            right = f"({right} | 1ULL)"
        if op in ("<<", ">>"):
            right = f"({right} & 63ULL)"
        return f"({left} {op} {right})"

    def test(depth: int) -> str:
        # Only use effectful calls in sequenced contexts. A later operand
        # must see exactly the writes of whichever callbacks ran earlier.
        if not depth:
            if rng.randrange(2):
                return f"(visit(p, q, {expr(2)}) & {rng.randrange(1, 16)}ULL)"
            return f"({expr(1)} {choose(('==', '!=', '<', '<=', '>='))} {expr(1)})"
        return f"({test(depth - 1)} {choose(('&&', '||'))} {test(depth - 1)})"

    added = ("*p", "trace", "q", "other[j]", "shared")
    toggled = ("reserve[i]", "*focus", "*slot", "first[j]", "row[i]")
    return {
        "effects": f"""\
            if ({test(2)}) {{ {choose(added)} += {expr(3)}; }}
            else if ({test(1)}) {{ {choose(toggled)} ^= {expr(2)}; }}
            U* oldFocus = focus;
            if ({test(1)}) focus = reserve + i;
            else focus = reserve + j;
            *oldFocus = {expr(2)};
""",
        "gain": f"{test(1)} ? visit(p, q, {expr(2)}) : {expr(2)}",
        "mix": f"{test(2)} ? (gain ^ {expr(3)}) : (now + {expr(3)})",
    }


def generate(seed: int) -> str:
    rng = random.Random(seed)
    choose = rng.choice
    variant, definitions, decision = VARIANTS[seed % len(VARIANTS)]
    width = rng.randrange(2, 7)

    def odd() -> str:
        return f"{rng.getrandbits(64) | 1}ULL"

    settings = dict(
        seed=seed, variant=variant, definitions=definitions, width=width,
        decision=Template(decision).substitute(width=width),
        initial=odd(), start=odd(), factor=odd(), multiplier=odd(),
        bit=f"{1 << rng.randrange(16)}ULL", flag=f"{1 << rng.randrange(16)}ULL",
        update=choose(("q + x", "*focus ^ x", "(*p + q) * x", "trace + q + *p")),
        outer=choose(("first", "other", "(result & 1ULL) ? first : other")),
        index=choose(("i", f"(i + state) % {width}", f"{width} - 1 - i")),
        pointer=choose(("slot", "row + j", "&shared", "focus", "(j & 1ULL) ? row + j : slot")),
        reference=choose(("*slot", "shared", "other[j]", "*focus", "j ? *p : row[i]")),
        skip=choose(("!(before & 7ULL)", "j && (previous & 3ULL) == 2", "(i ^ j) == 1")),
        stop=choose(("!(gain & 31ULL)", "(trace & 15ULL) == 2", "i && j && now == before")),
        leave=choose(("!(result & 3ULL)", "*slot == previous", "(i + j) == 2")),
        effects="", gain="visit(p, q, result + i + j)",
        mix=choose(("previous + gain + now", "(before ^ q) * (result + 1ULL) + trace",
                    "(result ^ *focus) + (gain ^ previous) * now", "now ^ (shared + before + j)")),
    )
    # Alternate ordinary and effectful conditions in full passes over
    # the variants. The default 32 seeds exercise both paths.
    if (seed // len(VARIANTS)) % 2:
        settings.update(conditions(rng))
    return PROGRAM.substitute(settings)


if __name__ == "__main__":
    raise SystemExit(main(generate, default_count=2 * len(VARIANTS), description=__doc__))
