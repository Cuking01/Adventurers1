#!/usr/bin/env python3
"""Generate reproducible C++17 strategy programs and compare every decision.

Native code is generated here, compiled with UBSan and executed without a
sandbox. No external C++ inputs are accepted. Use --seed N --emit to see one
program. All source operands involved in wrapping arithmetic are unsigned
long long, including the constants in generated expressions.
"""
from __future__ import annotations

import argparse
from collections.abc import Callable
import math
from pathlib import Path
import random
import shutil
from string import Template
import subprocess
import sys
import tempfile

from differential import execute
import strategy_device


# Every score expression is pure. Division, remainder and shifts are valid
# even for a zero, maximum or adversarially wrapped input.
def expression(rng: random.Random, depth: int) -> str:
    if not depth or rng.randrange(6) == 0:
        return rng.choice(("u.hp", "u.armor", "u.delay", "salt", f"{rng.getrandbits(64)}ULL"))
    lhs = expression(rng, depth - 1)
    rhs = expression(rng, depth - 1)
    if rng.randrange(5) == 0:
        # The language must short-circuit the potentially invalid operation.
        guard = rng.choice(("u.hp && salt / u.hp <= u.armor",
                            "!u.delay || salt % u.delay == 0",
                            "salt < 64ULL && (u.hp << salt) > u.armor"))
        return f"(({guard}) ? {lhs} : {rhs})"
    op = rng.choice(("+", "-", "*", "^", "&", "|", "<<", ">>", "/", "%"))
    if op in ("/", "%"):
        rhs = f"({rhs} | 1ULL)"
    if op in ("<<", ">>"):
        rhs = f"({rhs} & 63ULL)"
    return f"({lhs} {op} {rhs})"


PROGRAM = Template("""\
// strategy seed $seed, variant $variant
using U = unsigned long long;
struct Unit {
    U hp, armor, delay;
    bool ready(U limit) const { return hp && delay <= limit; }
};

U alpha(const Unit& u, U salt) { return $alpha; }
U beta(const Unit& u, U salt) { return $beta; }
using Score = U (*)(const Unit&, U);

template<class Rate>
U pick(Unit* team, U count, U flags, Rate rate) {
    U best = 0, target = count;
    for (U i = 0; i < count; ++i) {
        const Unit& u = team[i];
        if (!u.ready(flags & 7ULL)) continue;
        U price = rate(u, i ^ flags);
        if (target == count || price < best || (price == best && u.hp < team[target].hp)) {
            best = price;
            target = i;
        }
    }
    return best * 17ULL + target;
}
$extra
U serial = 0, history = $initial;
U decide() {
    U turn = serial++;
    U x = (turn + $step) * $odd;
    x ^= x >> 29;
    if (turn == 0) x = 0;
    if (turn == 1) x = ~0ULL;
    if (turn == 2) x = 1ULL << 63;
    U flags = history ^ (x >> 3);
    Unit team[$width]{};
    U count = 1ULL + flags % $width;
    for (U i = 0; i < count; ++i) {
        U bits = x >> (i * 8ULL);
        team[i].hp = (flags >> (i + 4) & 1ULL) ? 0 : (bits & 255ULL);
        team[i].armor = (flags >> (i * 5ULL)) & 127ULL;
        team[i].delay = (bits >> 5) & 7ULL;
    }
    U result = 0;
$decision
    history = (history ^ result ^ x) * $multiplier + turn;
    return history;
}
""")


# The default batch visits every form. References captured by a callback
# always refer to objects in its caller that outlive the invocation.
VARIANTS = (
    ("known", "", """\
    Score score = alpha;
    result = pick(team, count, flags, score);"""),
    ("table", "", """\
    Score scores[2] = {alpha, beta};
    Score score = scores[flags & 1ULL];
    U visits = 0;
    auto rate = [score, &visits](const Unit& u, U salt) {
        ++visits;
        return score(u, salt + visits);
    };
    result = pick(team, count, flags, rate);
    result ^= visits;"""),
    ("closure", "", """\
    U sum = 0;
    auto rate = [bias = x, &sum](const Unit& u, U salt) mutable {
        bias += u.armor;
        sum ^= bias;
        return (bias & 1ULL) ? alpha(u, salt) : beta(u, bias);
    };
    result = pick(team, count, flags, rate);
    result += sum;"""),
    ("object", """
class Policy {
    U weight;
public:
    Policy(U bias) : weight(bias) {}
    U operator()(const Unit& u, U salt) const {
        U cost = alpha(u, salt);
        if (cost & 1ULL) return cost ^ weight;
        return beta(u, weight + salt);
    }
};
""", """\
    Policy policy(flags);
    result = pick(team, count, flags, policy);"""),
    ("sort", "", """\
    U keys[$width]{}, order[$width]{};
    U live = 0;
    auto earlier = [&keys](U a, U b) {
        return keys[a] < keys[b] || (keys[a] == keys[b] && a < b);
    };
    for (U i = 0; i < count; ++i) {
        if (!team[i].hp) continue;
        keys[i] = alpha(team[i], flags) + beta(team[i], i);
        U j = live++;
        while (j && earlier(i, order[j-1])) {
            order[j] = order[j-1];
            --j;
        }
        order[j] = i;
    }
    for (U k = 0; k < live; ++k)
        result = result * 13ULL + order[k] + keys[order[k]];"""),
    ("switch", "", """\
    Score rate = alpha;
    for (U i = 0; i < count; ++i) {
        if (team[i].ready(flags & 7ULL)) rate = beta;
        else if (flags >> i & 1ULL) rate = alpha;
        result ^= rate(team[i], flags + result);
    }"""),
    ("recursion", """
U advance(U a, U b, U n) {
    if (!n) return a ^ b;
    if (a & 1ULL) return advance(b, a, n - 1);
    return advance(a + b, b ^ n, n - 1);
}
""", """\
    result = pick(team, count, flags, beta);
    result = advance(result, flags, 1ULL + (x & 15ULL));"""),
    ("cooldown", """
struct Cooldowns {
    U left[3];
    U update(U ability, U price) {
        U& value = left[ability];
        if (value) --value;
        else value = price % 9ULL;
        return value;
    }
};
Cooldowns cooldowns{};
""", """\
    for (U i = 0; i < count; ++i) {
        U key = alpha(team[i], flags);
        U remaining = cooldowns.update(key % 3ULL, key);
        if (!remaining || !team[i].hp) continue;
        team[i].delay = remaining;
        result += beta(team[i], key);
    }
    result ^= pick(team, count, flags, alpha);"""),
    ("dispatch", """
struct Modifier { U discount = 9; };
struct Rating {
    U base = 3;
    virtual U price(const Unit& u, U salt) const = 0;
};
struct Damage final : Modifier, Rating {
    U price(const Unit& u, U salt) const override {
        return alpha(u, salt + base) - discount;
    }
};
struct Control final : Rating {
    U price(const Unit& u, U salt) const override {
        return beta(u, salt - base);
    }
};
""", """\
    Damage damage;
    Control control;
    damage.discount = x;
    Rating* active = &damage;
    if (flags & 8ULL) active = &control;
    auto score = [active](const Unit& u, U salt) { return active->price(u, salt); };
    result = pick(team, count, flags, score);"""),
    ("scope", """
struct Effect {
    U* total;
    U amount;
    Effect(U& dst, U cost) : total(&dst), amount(cost) {}
    ~Effect() { *total = *total * 19ULL + amount; }
};
""", """\
    for (U i = 0; i < count; ++i) {
        Effect turnCost(result, alpha(team[i], flags));
        if (!team[i].hp) continue;
        Effect hitCost(result, beta(team[i], x));
        if (team[i].ready(flags & 7ULL)) break;
        result ^= team[i].armor;
    }"""),
    ("snapshot", "", """\
    auto assess = [team, count, cursor = x](const Unit& u, U salt) mutable {
        Unit& ally = team[cursor % count];
        ally.armor += u.delay;
        ++cursor;
        return alpha(ally, salt) + beta(u, ally.armor);
    };
    team[0].armor += 13;
    result = pick(team, count, flags, assess);
    result ^= team[0].armor;"""),
    ("window", """
template<class T> struct View {
    const T* data;
    U length;
    const T& operator[](U pos) const { return data[pos]; }
    template<class Step>
    U fold(U sum, Step step) const {
        for (U i = 0; i < length; ++i) sum = step(sum, (*this)[i]);
        return sum;
    }
};
""", """\
    View<Unit> view{team, count};
    Score rate = beta;
    auto combine = [rate](U cost, const Unit& u) {
        return u.hp ? cost + rate(u, cost) : cost;
    };
    result = view.fold(flags, combine);"""),
    ("adjacent", "", """\
    for (U i = 0; i < count; ++i) {
        if (!team[i].hp) continue;
        U cost = alpha(team[i], flags);
        if (i && team[i-1].hp) cost ^= beta(team[i-1], cost);
        if (i+1 < count && team[i+1].hp) cost += alpha(team[i+1], cost);
        if ((cost & 7ULL) > team[i].delay) team[i].hp = 0;
        result += cost;
    }
    for (const auto& u : team) result = result * 31ULL + u.hp;"""),
    ("rules", """
Score select(U bit) {
    if (bit) return [](const Unit& u, U x) -> U { return alpha(u, x) + u.delay; };
    return beta;
}
struct Rule { Score price; U priority; };
""", """\
    Rule rules[2] = {{alpha, x}, {select(flags & 3ULL), flags}};
    auto rate = [&rules](const Unit& u, U salt) {
        Rule& rule = rules[u.delay & 1ULL];
        return rule.price(u, salt) + rule.priority;
    };
    result = pick(team, count, flags, rate);"""),
    ("alias", "", """\
    U totals[$width]{};
    for (U i = 0; i < count; ++i) {
        U& next = totals[(x + i) % count];
        U* alternate = &totals[(flags ^ i) % count];
        U old = *alternate;
        next += alpha(team[i], old);
        *alternate = beta(team[i], next + old);
        result ^= next;
    }
    for (U i = 0; i < count; ++i) result = result * 5ULL + totals[i];"""),
    ("nested", """
template<class Rate>
auto track(Rate score, U scale, U& log) {
    return [score, scale, &log](const Unit& u, U salt) {
        U cost = score(u, salt) * scale;
        log = log * 7ULL + cost;
        return cost ^ log;
    };
}
""", """\
    U audit = 0;
    auto score = [x](const Unit& u, U salt) { return beta(u, salt + x); };
    auto rate = track(score, flags | 1ULL, audit);
    result = pick(team, count, flags, rate);
    result += audit;"""),
)


def generate(seed: int) -> str:
    rng = random.Random(seed)
    variant, extra, decision = VARIANTS[seed % len(VARIANTS)]
    width = rng.randrange(3, 8)
    return PROGRAM.substitute(
        seed=seed, variant=variant, width=width, extra=extra,
        alpha=expression(rng, 3), beta=expression(rng, 3),
        decision=Template(decision).substitute(width=width),
        initial=f"{rng.getrandbits(64)}ULL", step=f"{rng.getrandbits(64)}ULL",
        odd=f"{rng.getrandbits(64) | 1}ULL", multiplier=f"{rng.getrandbits(64) | 1}ULL",
    )


def results(command: list[str], count: int, timeout: float) -> list[int]:
    lines = execute(command, timeout).splitlines()
    if len(lines) != count or not all(line.isdecimal() and int(line) < (1 << 64) for line in lines):
        raise RuntimeError(f"{command[0]} expected {count} unsigned results, got {len(lines)} lines {lines[:3]}")
    return [int(line) for line in lines]


def native(cxx: str, batch: list[tuple[int, str]], args: argparse.Namespace, temp: Path) -> list[int]:
    # Group the native builds. Each namespace owns its own types and state.
    # The driver is not part of the program submitted to advcc.
    declarations = []
    calls = []
    for i, (seed, program) in enumerate(batch):
        declarations.append(f'namespace fixture{i} {{\n#line 1 "strategy_{seed}.cpp"\n{program}}}\n')
        calls.append(f'for (unsigned long long i = 0; i < {args.inputs}; ++i) '
                     f'std::printf("%llu\\n", fixture{i}::decide());')
    source = temp / "reference.cpp"
    source.write_text("".join(declarations) + """
#line 1 "strategy_driver.cpp"
#include <climits>
#include <cstdio>
static_assert(ULLONG_MAX == 0xffffffffffffffffULL);
int main() {
""" + "\n".join(calls) + "\n}\n", encoding="utf-8")
    exe = str(temp / "reference.exe")
    try:
        execute([cxx, "-std=c++17", "-O1", "-pedantic-errors", "-fno-fast-math", "-ffp-contract=off",
                 "-fsanitize=undefined",
                 "-fno-sanitize-recover=all", str(source), "-o", exe], args.timeout)
        return results([exe], len(batch) * args.inputs, args.timeout)
    except RuntimeError as error:
        first = batch[0][0]
        if args.save_failures:
            args.save_failures.mkdir(parents=True, exist_ok=True)
            path = args.save_failures / f"reference_{first}.cpp"
            shutil.copyfile(source, path)
            print(f"saved {path}", file=sys.stderr)
        raise RuntimeError(f"native batch --seed {first} --generated {len(batch)} "
                           f"--batch-size {len(batch)} --inputs {args.inputs}\n{error}") from error


def failure(args: argparse.Namespace, seed: int, program: str, why: str) -> None:
    print(f"FAIL --seed {seed} --generated 1 --inputs {args.inputs}\n{why}", file=sys.stderr)
    if args.save_failures:
        args.save_failures.mkdir(parents=True, exist_ok=True)
        path = args.save_failures / f"strategy_{seed}.cpp"
        path.write_text(program, encoding="utf-8")
        print(f"saved {path}", file=sys.stderr)


def run(args: argparse.Namespace, temp: Path, program_for: Callable[[int], str],
        oracle: Callable[[int, int], list[int]] | None = None) -> int:
    if args.android_dir:
        return strategy_device.run(args, temp, program_for, failure, oracle)
    device = strategy_device.read(args.device_results, args.inputs) if args.device_results else None
    passed = 0
    end = args.seed + args.generated
    for start in range(args.seed, end, args.batch_size):
        batch = [(seed, program_for(seed)) for seed in range(start, min(end, start + args.batch_size))]
        references = {cxx: native(cxx, batch, args, temp) for cxx in args.cxx}
        for i, (seed, program) in enumerate(batch):
            lo, hi = i * args.inputs, (i + 1) * args.inputs
            observed = {cxx: output[lo:hi] for cxx, output in references.items()}
            try:
                if oracle:
                    observed["Python"] = oracle(seed, args.inputs)
                if device is not None:
                    observed["Android -O0/-O1/-O2"] = strategy_device.replay(device, seed, program, args.inputs)
                elif not args.native_only:
                    source = temp / f"strategy_{seed}.cpp"
                    source.write_text(program, encoding="utf-8")
                    for level in ("-O0", "-O1", "-O2"):
                        # Generated strategies stress recursive calls before optimization.
                        command = [args.advcc, level, "-nostdinc++", "-I" + str(strategy_device.STDLIB),
                                   "--stack-words", str(strategy_device.STACK), "--run",
                                   "--repeat", str(args.inputs), str(source)]
                        observed[level] = results(command, args.inputs, args.timeout)
                for decision in range(args.inputs):
                    row = {k: v[decision] for k, v in observed.items()}
                    if len(set(row.values())) != 1:
                        raise RuntimeError(f"decision {decision} (zero-based) {row}")
            except RuntimeError as error:
                failure(args, seed, program, str(error))
                if not args.keep_going:
                    return 1
            else:
                passed += 1
    mode = "Android report" if device is not None else "native only" if args.native_only else "advcc"
    sources = (["Python"] if oracle else []) + [f"native UBSan {cxx}" for cxx in args.cxx]
    print(f"{passed}/{args.generated} strategies passed, {args.inputs} decisions each, "
          f"first seed {args.seed}, {mode}, {', '.join(sources)}")
    return int(passed != args.generated)


def main(program_for: Callable[[int], str] | None = None, *,
         default_count: int = len(VARIANTS), default_inputs: int = 32, description: str = __doc__,
         oracle: Callable[[int, int], list[int]] | None = None) -> int:
    if program_for is None:
        program_for = generate
    parser = argparse.ArgumentParser(description=description)
    parser.add_argument("--advcc", default="advcc")
    parser.add_argument("--cxx", action="append", help="repeatable native compiler, default g++")
    parser.add_argument("--seed", type=lambda s: int(s, 0), default=0xAD00)
    parser.add_argument("--generated", type=int, default=default_count)
    parser.add_argument("--inputs", type=int, default=default_inputs, help="decisions per program")
    parser.add_argument("--batch-size", type=int, default=16, help="native programs per translation unit")
    parser.add_argument("--timeout", type=float, default=30, help="seconds per subprocess")
    parser.add_argument("--save-failures", type=Path, metavar="DIR")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--native-only", action="store_true")
    mode.add_argument("--android-dir", type=Path,
                      help="use an Android advcc_corpus batch instead of running desktop compilers")
    mode.add_argument("--device-results", type=Path,
                      help="compare a verified strategy report with native compilers, no adb or advcc")
    parser.add_argument("--device-output", type=Path, help="save an Android batch after all levels agree")
    parser.add_argument("--keep-going", action="store_true")
    parser.add_argument("--emit", action="store_true", help="print the first generated program and exit")
    args = parser.parse_args()
    if args.seed < 0 or min(args.generated, args.inputs, args.batch_size) <= 0:
        parser.error("expected a nonnegative seed and positive counts")
    if not math.isfinite(args.timeout) or args.timeout <= 0:
        parser.error("expected a finite positive timeout")
    if args.inputs >= 1 << 32:
        parser.error("--inputs must fit the VM --repeat count")
    if args.emit:
        sys.stdout.write(program_for(args.seed))
        return 0
    if args.device_output and not args.android_dir:
        parser.error("--device-output requires --android-dir")
    if args.android_dir and args.cxx:
        parser.error("use --cxx with --device-results after capturing a device batch")
    args.cxx = [] if args.android_dir else list(dict.fromkeys(args.cxx or ["g++"]))
    desktop = not (args.native_only or args.android_dir or args.device_results)
    for command in args.cxx + ([args.advcc] if desktop else []):
        if not shutil.which(command):
            parser.error(f"compiler unavailable: {command}")
    with tempfile.TemporaryDirectory(prefix="advcc-strategy-") as directory:
        try:
            return run(args, Path(directory), program_for, oracle)
        except (OSError, ValueError, RuntimeError, subprocess.TimeoutExpired) as error:
            print(error, file=sys.stderr)
            return 1


if __name__ == "__main__":
    sys.exit(main())
