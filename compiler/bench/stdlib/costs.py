#!/usr/bin/env python3
"""Measure fixed VM workloads, check their results, and inspect packed node access."""
import argparse
from pathlib import Path
import re
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
HEADERS = HERE.parents[1] / "stdlib"
TABLES = ("set", "map", "unordered_set", "unordered_map")
SEQUENCES = ("vector", "inplace_vector", "deque", "string")
SORTS = ("sort", "stable_sort")
WORKLOADS = (*TABLES, *SEQUENCES, *SORTS, "callback", "fold", "links")
FIELDS = ("left", "right", "parent", "red")
TABLE_OPS = (
    ("start", 1, 0), ("insert", 32, 32), ("occupied_words", 1, None),
    ("find_hit", 32, 32), ("find_miss", 32, 0), ("duplicate", 32, 0),
    ("iterate", 32, 1024), ("erase", 16, 16), ("refill", 32, 16),
    ("clear", 32, 0), ("retained_words", 1, None), ("released_words_in_use", 1, 0),
)
SEQUENCE_OPS = (
    ("start", 1, 0), ("append", 32, 32), ("occupied_words", 1, None),
    ("index", 32, 528), ("iterate", 32, 528), ("pop_back", 16, 16),
    ("refill", 16, 32), ("erase_middle", 8, 24), ("insert_middle", 8, 32),
    ("clear", 32, 0), ("retained_words", 1, None), ("released_words_in_use", 1, 0),
)


def command(argv):
    result = subprocess.run(argv, text=True, capture_output=True, timeout=180)
    if result.returncode:
        raise RuntimeError(f"{' '.join(str(x) for x in argv)}\n{result.stderr[-2000:]}")
    return result


def run(args, image, opt, source, define, repeat, inputs):
    flags = []
    for directory in [*args.include, HEADERS]:
        flags.extend(["-I", directory])
    cmd = [args.advcc, "-nostdinc++", *flags, f"-O{opt}", "--stats", "--run", "--repeat", str(repeat),
           "--budget", "5000000", "--stack-words", "2048", "-o", image]
    if define:
        cmd.append(f"-D{define}")
    for value in inputs:
        cmd.extend(["--arg", str(value)])
    result = command([*cmd, HERE / source, "-lnew"])
    costs = [int(n) for n in re.findall(r"^decision cost (\d+)/", result.stderr, re.M)]
    init = re.search(r"^initialization cost (\d+)/", result.stderr, re.M)
    values = [int(n) for n in result.stdout.split()]
    if not init or len(costs) != repeat or len(values) != repeat:
        raise RuntimeError(f"unexpected --stats output from {source}")
    return int(init[1]), costs, values


def line(opt, name, op, count, cost, value, code="-"):
    print(opt, name, op, count, cost, f"{cost/count:.2f}", value, code, sep="\t", flush=True)


def container(args, image, opt, name):
    if name in TABLES:
        source, group, operations = "associative.cpp", TABLES, TABLE_OPS
    else:
        source, group, operations = "sequence.cpp", SEQUENCES, SEQUENCE_OPS
    init, costs, values = run(args, image, opt, source, f"CONTAINER={group.index(name)}", len(operations), [7])
    line(opt, name, "init", 1, init, "-")
    for (op, count, want), cost, value in zip(operations, costs, values):
        if want is not None and value != want:
            raise RuntimeError(f"{name}.{op} returned {value}, expected {want}")
        line(opt, name, op, count, cost, value)
        if args.check_vector and opt == 2 and name in ("vector", "inplace_vector") and op == "clear":
            # Include the phase dispatch and return. Leave room for codegen
            # changes, but catch a decrement loop over all 32 integers.
            if cost > 48:
                raise RuntimeError(f"{name}.{op} used {cost}, limit 48")
    if values[10] < 0 or values[2] < values[10]:
        raise RuntimeError(f"inconsistent heap usage for {name}")
    if name in ("set", "map", "inplace_vector"):
        expected = {"set": 96, "map": 128, "inplace_vector": 0}[name]
        if values[2] != expected or values[10]:
            raise RuntimeError(f"unexpected compact allocation for {name}")


def sorting(args, image, opt, name):
    cases = []
    for n in (16, 64, 192):
        base = list(range(n))
        swapped = base.copy()
        swapped[1], swapped[-2] = swapped[-2], swapped[1]
        cases.extend([("ascending", base), ("descending", base[::-1]),
                      ("permuted", [(i * 59 + 7) % n for i in base]),
                      ("repeated", [(i * 13 + 7) % 5 for i in base]), ("swapped", swapped)])
    init, costs, values = run(args, image, opt, "sorting.cpp", f"STABLE={int(name == 'stable_sort')}",
                              3 * len(cases), [7])
    line(opt, name, "init", 1, init, "-")
    for index, (pattern, data) in enumerate(cases):
        n = len(data)
        ordered = sorted(data)
        want = [n, ordered[n // 2], sum(i * x for i, x in enumerate(ordered, 1))]
        got = values[3 * index:3 * index + 3]
        if got != want:
            raise RuntimeError(f"{name}.{pattern}({n}) returned {got}, expected {want}")
        cost = costs[3 * index + 1]
        line(opt, name, pattern, n, cost, got[2])
        if args.check_sort and opt == 2 and n == 192:
            limit = {"ascending": 3500, "descending": 5500, "swapped": 3500}.get(pattern, 60000)
            if cost > limit:
                raise RuntimeError(f"{name}.{pattern}({n}) used {cost}, limit {limit}")


def callback(args, image, opt):
    names = ("start", "plain", "lambda", "bind_front", "function_ref", "function",
             "move_only_function", "transform_view", "for_each")
    init, costs, values = run(args, image, opt, "callback.cpp", None, len(names), [7])
    line(opt, "callback", "init", 1, init, "-")
    for i, (op, cost, value) in enumerate(zip(names, costs, values)):
        want = 1808 if i else 0
        if value != want:
            raise RuntimeError(f"callback.{op} returned {value}, expected {want}")
        line(opt, "callback", op, 32, cost, value)


def reduction(args, image, opt):
    names = ("iota", "plain", "accumulate", "fold_left", "fold_left_with_iter",
             "fold_right", "fold_left_first", "fold_right_last")
    init, costs, values = run(args, image, opt, "fold.cpp", None, len(names), [7])
    line(opt, "fold", "init", 1, init, "-")
    for i, (op, cost, value) in enumerate(zip(names, costs, values)):
        want = 33 if i == 0 else 7 + sum(range(1, 33))
        if value != want:
            raise RuntimeError(f"fold.{op} returned {value}, expected {want}")
        line(opt, "fold", op, 32, cost, value)
        if args.check_fold and opt == 2 and i >= 3 and cost > 2 * costs[1]:
            raise RuntimeError(f"{op} used {cost}, more than twice the plain loop cost of {costs[1]}")


def packed(args, image, opt, op):
    field = op % 4
    position, width = field * 21, 21 if field != 3 else 1
    mask = (1 << width) - 1
    word = 711 | (1403 << 21) | (6219 << 42) | (1 << 63)
    inputs = [word]
    if op < 4:
        want = (word >> position) & mask
        label = f"get_{FIELDS[field]}"
    else:
        value = 787 if field != 3 else 0
        want = (word & ~(mask << position)) | (value << position)
        inputs.append(value)
        label = f"set_{FIELDS[field]}"
    _, costs, values = run(args, image, opt, "packed.cpp", f"OP={op}", 1, inputs)
    if values[0] != want:
        raise RuntimeError(f"{label} returned {values[0]:#x}, expected {want:#x}")
    assembly = command([args.advcc, "-S", image]).stdout
    code = re.findall(r"^\s*\d+\s+([A-Z0-9_]+)\b", assembly, re.M)
    if not code:
        raise RuntimeError(f"could not parse the disassembly of {label}")
    line(opt, "links", label, 1, costs[0], values[0], ",".join(code))
    # Keep this check opt-in. It deliberately avoids binding to exact slots.
    if opt == 2 and args.check_links and field != 3:
        expected = ("BFI",) if op >= 4 else (("BFE",) if field else ("AND", "BFE"))
        if not any(insn in code for insn in expected) or costs[0] > 3:
            raise RuntimeError(f"{label} expected {' or '.join(expected)} with at most three executed instructions"
                               f"\n{assembly}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("advcc", type=Path, help="advcc executable with matching libnew.a")
    parser.add_argument("--opt", choices=(0, 1, 2), type=int, action="append", help="repeatable, default 2")
    parser.add_argument("--case", choices=WORKLOADS, action="append")
    parser.add_argument("-I", dest="include", type=Path, action="append", default=[],
                        help="optional header overlay before compiler/stdlib")
    parser.add_argument("--check-fold", action="store_true", help="bound integer reduction overhead at O2")
    parser.add_argument("--check-links", action="store_true", help="check address field costs at O2")
    parser.add_argument("--check-sort", action="store_true", help="check long-range sorting costs at O2")
    parser.add_argument("--check-vector", action="store_true", help="bound scalar vector clear costs at O2")
    args = parser.parse_args()
    print("opt\tcase\toperation\tcount\tcost\tcost_each\tresult\topcodes")
    with tempfile.TemporaryDirectory() as tmp:
        image = Path(tmp) / "workload.advm"
        for opt in args.opt or [2]:
            for name in args.case or WORKLOADS:
                if name == "links":
                    for op in range(8):
                        packed(args, image, opt, op)
                elif name in SORTS:
                    sorting(args, image, opt, name)
                elif name == "fold":
                    reduction(args, image, opt)
                elif name == "callback":
                    callback(args, image, opt)
                else:
                    container(args, image, opt, name)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RuntimeError, subprocess.TimeoutExpired) as exc:
        print(exc, file=sys.stderr)
        sys.exit(1)
