#!/usr/bin/env python3
"""Compile and play fixed strategy fixtures. Compare events, not log formatting.

Use separate output directories for each revision. A traced runner also records
the exact SYS wire traffic. --android takes a serial and an ARM64 --runner.
"""

import argparse
import contextlib
import itertools
from pathlib import Path
import re
import shlex
from statistics import median
import subprocess
import time

try:
    import resource
except ImportError:  # Windows
    resource = None

ROOT = Path(__file__).resolve().parents[1]
CASES = ("ice", "copper", "sunshine", "three", "five", "mixed", "multi", "arbitration", "basic")


def parse_seed(value):
    # Match Seed::parse. The spelling is also used in artifact filenames.
    if re.fullmatch(r"0[xX][a-fA-F0-9]{1,64}", value):
        return hex(int(value, 16))
    if re.fullmatch(r"[0-9]{1,20}", value) and int(value) < 1 << 64:
        return str(int(value))
    raise argparse.ArgumentTypeError("expected uint64 decimal or 0x-prefixed 256-bit hex seed")


def sources(case, lang):
    if case in ("three", "five"):
        names = [case]
        if lang == "cpp":
            names.extend(("targets", "copper", "ice", "sunshine"))
        return [f"benchmarks/strategies/{s}.{lang}" for s in names]
    if case in ("copper", "ice", "sunshine"):
        if lang == "cpp":
            return ["tests/ice_template.cpp", f"sdk/templates/{case}.cpp", "sdk/templates/arbiter.cpp"]
        return [f"tests/{case}_template.ts"]
    if case == "multi":
        return ["tests/multi_action.adv.cpp" if lang == "cpp" else "tests/multi_action.ts"]
    if case == "arbitration":
        return ["tests/arbitration.ts"] if lang == "ts" else []
    if case == "basic":
        return ["sdk/examples/team.cpp"] if lang == "cpp" else []
    return [f"sdk/examples/{case}.{lang}"]


def compile_image(args, case, lang, level, gc, target):
    cc = args.bin / ("advcc" if lang == "cpp" else "advtsc")
    archives = args.gc_dir if lang == "ts" and args.gc_dir else args.bin / "lib"
    cmd = [cc, f"-O{level}", "-L", archives]
    if lang == "cpp":
        cmd += ["-Isdk", "-nostdinc++", "-I", args.headers]
    else:
        cmd.append(f"-lgc{gc}")
    if level == 0 and not args.default_stack:
        # Older compilers need this for several fixtures. Keep the same
        # heap boundary on both sides of a historical comparison.
        cmd += ["--stack-words", "1536"]
    cmd += [*sources(case, lang), "-o", target, "-S"]

    def cpu():
        job = resource.getrusage(resource.RUSAGE_CHILDREN)
        return job.ru_utime + job.ru_stime

    with target.with_suffix(".s").open("wb") as listing:
        previous = cpu() if resource else None
        start = time.monotonic_ns()
        subprocess.run(cmd, cwd=ROOT, check=True, stdout=listing)
        stats = f"compile_wall_ns {time.monotonic_ns() - start}\n"
        if resource:
            stats += f"compile_cpu_us {round((cpu() - previous) * 1e6)}\n"
    target.with_suffix(".compile").write_text(stats, encoding="utf-8")


def schedule(rounds):
    for i in range(rounds):
        yield from ("ABBA" if i % 2 == 0 else "BAAB")


@contextlib.contextmanager
def runner(args):
    if not args.android:
        def local(case, image, events, flags, before=None):
            def command(path):
                return [args.runner, case, path, "--skills", ROOT / "core/heroes/skills.txt"]
            if before:
                return "".join(subprocess.check_output([*command(before if tag == "A" else image), *flags],
                                                       text=True) for tag in schedule(args.timing_rounds))
            return subprocess.check_output(
                [*command(image), "--events", events, *flags], text=True)
        yield local
        return

    def adb(*cmd):
        return subprocess.check_output(["adb", "-s", args.android, *cmd], text=True)

    directory = adb("shell", "mktemp -d /data/local/tmp/adv-study-XXXXXXXX").strip()
    if not re.fullmatch(r"/data/local/tmp/adv-study-[a-zA-Z0-9]+", directory):
        raise RuntimeError("unexpected temporary path")
    try:
        adb("push", "-Z", str(args.runner), directory + "/bench")
        adb("push", "-Z", str(ROOT / "core/heroes/skills.txt"), directory + "/skills.txt")
        adb("shell", f"chmod 700 {directory}/bench")

        def device(case, image, events, flags, before=None):
            affinity = [] if args.android_cpu is None else ["taskset", f"{1 << args.android_cpu:x}"]
            adb("push", "-Z", str(image), directory + "/image")
            if before:
                # Keep both images resident. No transfers, event output or
                # host-side scheduling in between the timed processes.
                adb("push", "-Z", str(before), directory + "/before")
                cmds = [shlex.join([*affinity, "./bench", case, "before" if tag == "A" else "image", *flags])
                        for tag in schedule(args.timing_rounds)]
                return adb("shell", "-T", "cd " + directory + " && " + " && ".join(cmds))
            cmd = shlex.join([*affinity, "./bench", case, "image", "--events", "events", *flags])
            report = adb("shell", "-T", "cd " + directory + " && " + cmd)
            adb("pull", "-Z", directory + "/events", str(events))
            return report
        yield device
    finally:
        adb("shell", "rm", "-rf", directory)


# None in the input column preserves the full variable-length argument list.
SYS_WIDTHS = {
    3: (1, 1), 0x101: (1, 1), 0x102: (1, 1), 0x103: (1, 1),
    0x104: (1, 1), 0x107: (1, 1), 0x10a: (1, 6),
    0x201: (2, 1), 0x203: (2, 3), 0x204: (None, 3),
    0x302: (1, 1), 0x304: (2, 1), 0x305: (3, 1),
    0x500: (None, 1), 0x504: (None, 0),
    0x505: (1, 1), 0x507: (1, 0), 0x1103: (2, 1)
}


def logical_sys(line):
    # Only for comparing the paired three/five fixtures. C++ passes short
    # buffers; TS uses a shared three-cell scratch for scalar queries. Never
    # ignore trailing skill parameters or a change in order, target or status.
    before, after = line.split(" -> ")
    _, op, *inputs = before.split()
    status, *outputs = after.split()
    n = int(op)
    if n not in SYS_WIDTHS:
        return line
    count, width = SYS_WIDTHS[n]
    return (op, inputs[:count], status, outputs[:width] if status == "0" else [])


def events(path, mode):
    with path.open(encoding="utf-8") as src:
        for line in src:
            if line.startswith("sys "):
                if mode == "actions":
                    continue
                if mode == "semantic":
                    yield logical_sys(line)
                    continue
            yield line.strip()


def compare(reference, current, mode):
    # Exact traces are normally byte-identical. Fall through to the
    # line-by-line diagnostic on any difference, including line endings.
    if mode == "exact":
        with reference.open("rb") as left, current.open("rb") as right:
            while True:
                chunk = left.read(65536)
                if chunk != right.read(65536):
                    break
                if not chunk:
                    return
    pairs = itertools.zip_longest(events(reference, mode), events(current, mode))
    tick = "init"
    for i, (expected, actual) in enumerate(pairs, 1):
        if expected != actual:
            raise RuntimeError(f"{reference.name} vs {current.name} ({mode}), event {i}, {tick}: "
                               f"{expected!r} != {actual!r}")
        if isinstance(actual, str):
            if actual.startswith(("init ", "tick ")):
                tick = actual
            elif actual.startswith("action "):
                tick = "action list"


def compare_time(args, play, scenario, image, events_file, flags):
    before = args.time_against / image.name
    original = events_file.with_suffix(".before")
    play(scenario, before, original, flags)
    compare(original, events_file, "exact")
    raw = play(scenario, image, None, flags, before)
    events_file.with_suffix(".timing").write_text(raw, encoding="utf-8")
    order = list(schedule(args.timing_rounds))
    for phase in ("init_ns", "decision_ns"):
        samples = [list(map(int, row.split()[1:])) for row in raw.splitlines() if row.startswith(phase + " ")]
        if len(samples) != len(order) or len({row[0] for row in samples}) != 1:
            raise RuntimeError("missing or inconsistent timing samples")
        # Compare equal-work totals inside each four-process round first.
        # Alternate the first image between rounds to reduce warmup bias.
        improvements = []
        for i in range(0, len(order), 4):
            pair = list(zip(order[i:i + 4], samples[i:i + 4]))
            old = sum(row[1] for tag, row in pair if tag == "A")
            new = sum(row[1] for tag, row in pair if tag == "B")
            if old:
                improvements.append(100 * (1 - new / old))
        times = [median(row[1] / row[0] for tag, row in zip(order, samples) if tag == label)
                 for label in "AB"]
        change = f"{median(improvements):.2f}%" if improvements else "unmeasurable"
        print(events_file.stem, phase, "mean", round(times[0]), "->", round(times[1]),
              "median paired reduction", change, flush=True)


def report_saved(args, stem):
    """Compare counters only after checking the actual work in both recordings."""
    def read(directory):
        path = directory / (stem + ".stats")
        rows = [line.split() for line in path.read_text(encoding="utf-8").splitlines() if line.strip()]
        values = {k: list(map(int, v)) for k, *v in rows if k not in {"pc", "function", "opcode", "sys"}}
        for phase in ("init", "decision"):
            if phase + "_instructions" in values:
                cost, insns, extra = (values[phase + s] for s in ("_cost", "_instructions", "_sys_extra"))
                if not (cost[0] == insns[0] == extra[0] and cost[1] == insns[1] + extra[1]):
                    raise RuntimeError(f"inconsistent {phase} counters in {path}")
        return values, rows

    now, rows = read(args.report)
    old = None
    if args.reference:
        name = stem + ".events"
        compare(args.reference / name, args.report / name, "exact")
        old, _ = read(args.reference)
        if (("stack" in old) != ("stack" in now) or any(
                old[k][0] != now[k][0] for k in ("init_cost", "decision_cost", "ticks", "outcome"))):
            raise RuntimeError(f"trace mode or work differs for {stem}")

    def value(key, index=0):
        if key not in now:
            return "-"
        n = now[key][index]
        if old is None:
            return str(n)
        b = old[key][index]
        change = f"({(n - b) * 100 / b:+.1f}%)" if b and n != b else ""
        return f"{b}->{n}{change}" if b != n else str(n)

    print(stem, "decisions", now["decision_cost"][0], "static", value("size"),
          "stack", value("stack"), "init", value("init_cost", 1))
    print("  cost", value("decision_cost", 1), "instructions", value("decision_instructions", 1),
          "SYS extra", value("decision_sys_extra", 1), "median", value("decision_cost", 2),
          "p95", value("decision_cost", 3), "peak", value("decision_cost", 4))
    if args.hot:
        if "stack" not in now:
            raise RuntimeError("--hot requires an ADVENTURERS_VM_TRACE recording")
        # Preserve IDs. Different overloads can have the same printed name.
        functions = [r for r in rows if r[0] == "function" and int(r[4])]
        for row in sorted(functions, key=lambda r: -int(r[4]))[:args.hot]:
            print("  f" + row[1], " ".join(row[5:]), "calls", row[3], "instructions", row[4])
        for kind in ("opcode", "sys"):
            counts = [r for r in rows if r[0] == kind and int(r[2])]
            top = sorted(counts, key=lambda r: -int(r[2]))[:args.hot]
            if top:
                print(" ", kind, *(f"{r[1]}={r[2]}" for r in top))


def measure(args, play, case, image, seed, first, prior):
    stem = f"{image.stem}-{seed}-{first}" + ("-long" if args.endurance else "")
    if args.report:
        report_saved(args, stem)
        return
    events_file = args.out / (stem + ".events")
    flags = ["--seed", str(seed), "--first", first, "--repeat", str(args.repeat)]
    for option in ("words", "budget"):
        if value := getattr(args, option):
            flags += ["--" + option, str(value)]
    if args.pc:
        flags.append("--pc")
    if args.endurance:
        flags.append("--endurance")
    scenario = {"mixed": "three", "basic": "five"}.get(case, case)
    report = play(scenario, image, events_file, flags)
    (args.out / (stem + ".stats")).write_text(report, encoding="utf-8")
    if args.reference:
        compare(args.reference / events_file.name, events_file, "exact")
    # Check both GC layouts and all optimization levels within the same
    # language, then compare paired implementations independent of layout.
    lang = image.stem.split("-")[1]
    key = case, seed, first
    if key + (lang,) in prior:
        compare(prior[key + (lang,)], events_file, "exact")
    prior[key + (lang,)] = events_file
    if key in prior and prior[key][0] != lang:
        mode = "semantic" if case in ("three", "five") else "actions"
        compare(prior[key][1], events_file, mode)
    prior.setdefault(key, (lang, events_file))
    stats = {row[0]: row[1:] for line in report.splitlines() if (row := line.split())}
    samples, total, median, p95, peak = stats["decision_cost"]
    insns = stats.get("decision_instructions", ["-", "-"])[1]
    print(stem, stats["size"][0], samples, total, median, p95, peak, insns, flush=True)
    if args.time_against:
        if "decision_ns" not in stats:
            raise RuntimeError("--time-against requires a runner built without ADVENTURERS_VM_TRACE")
        compare_time(args, play, scenario, image, events_file, flags)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--bin", type=Path, help="directory containing advcc, advtsc and lib/")
    source.add_argument("--images", type=Path, help="reuse the .advm files from a prior run")
    source.add_argument("--report", type=Path, help="inspect saved .stats without running the VM")
    parser.add_argument("--hot", type=int, help="show the top N functions, opcodes and SYS IDs in --report")
    parser.add_argument("--runner", type=Path, help="strategy_bench executable")
    parser.add_argument("--out", type=Path)
    parser.add_argument("--headers", type=Path, default=ROOT / "compiler/stdlib")
    parser.add_argument("--gc-dir", type=Path, help="use the selected libgc16.a or libgc32.a from this directory")
    parser.add_argument("--reference", type=Path, help="compare with a prior run using the same trace mode")
    parser.add_argument("--time-against", type=Path, help="alternate with prior images using an untraced runner")
    parser.add_argument("--timing-rounds", type=int, default=7, help="four processes per paired round")
    parser.add_argument("--case", choices=CASES, nargs="+", default=["ice", "three", "five"])
    parser.add_argument("--lang", choices=["cpp", "ts"], nargs="+", default=["cpp", "ts"])
    parser.add_argument("--level", choices=[0, 1, 2], type=int, nargs="+", default=[2])
    parser.add_argument("--gc", choices=[16, 32], type=int, nargs="+", default=[16])
    parser.add_argument("--seed", nargs="+", type=parse_seed, default=["1"])
    parser.add_argument("--first", choices=["red", "blue"], nargs="+", default=["red"])
    parser.add_argument("--repeat", type=int, default=1)
    parser.add_argument("--budget", type=int, help="VM budget per invocation")
    parser.add_argument("--words", type=int, help="VM memory size in cells")
    parser.add_argument("--default-stack", action="store_true", help="use the default stack even at -O0")
    parser.add_argument("--pc", action="store_true")
    parser.add_argument("--endurance", action="store_true", help="high HP for long-running duels")
    parser.add_argument("--android", help="run on the selected ADB device")
    parser.add_argument("--android-cpu", type=int, help="pin only the device benchmark process to one core")
    args = parser.parse_args()
    if args.report:
        if any((args.runner, args.out, args.android, args.time_against, args.pc, args.default_stack,
                args.words is not None, args.budget is not None, args.repeat != 1)):
            parser.error("--report cannot be combined with execution options")
    elif not args.out or not args.runner:
        parser.error("--bin and --images require --runner and --out")
    if args.hot is not None and (not args.report or args.hot < 1):
        parser.error("--hot requires --report and a positive count")
    for name in ("bin", "images", "runner", "headers", "gc_dir", "out", "time_against"):
        if path := getattr(args, name):
            setattr(args, name, path.resolve())
    if args.gc_dir:
        if not args.bin:
            parser.error("--gc-dir requires --bin")
        # advtsc also searches its installed runtime. A missing archive
        # must not turn an explicit comparison into a run with that default.
        if "ts" in args.lang and any(sources(c, "ts") for c in args.case):
            for gc in args.gc:
                archive = args.gc_dir / f"libgc{gc}.a"
                if not archive.is_file():
                    parser.error(f"missing GC archive: {archive}")
    if any(v is not None and v < 1 for v in (args.repeat, args.words, args.budget)):
        parser.error("repeat, words and budget must be positive")
    if args.reference and args.reference.resolve() == args.out:
        parser.error("keep the reference directory separate")
    if args.time_against and args.time_against in (args.out, args.images):
        parser.error("keep the old images separate from the new images and output")
    if not 1 <= args.timing_rounds <= 32:
        parser.error("expected 1..32 paired timing rounds")
    if args.android_cpu is not None and (not args.android or not 0 <= args.android_cpu < 64):
        parser.error("--android-cpu requires --android and a CPU number in 0..63")
    if not any(sources(c, l) for c in args.case for l in args.lang):
        parser.error("no fixtures for the requested cases and languages")
    if not args.report:
        args.out.mkdir(parents=True, exist_ok=True)
        print("case static decisions total median p95 peak dynamic")
    prior = {}
    with (contextlib.nullcontext() if args.report else runner(args)) as play:
        for case, lang, level in itertools.product(args.case, args.lang, args.level):
            if not sources(case, lang):
                continue
            for gc in args.gc if lang == "ts" else [0]:
                tag = f"{case}-{lang}-O{level}" + (f"-gc{gc}" if gc else "")
                image = (args.images or args.out or args.report) / (tag + ".advm")
                if args.bin:
                    compile_image(args, case, lang, level, gc, image)
                for seed, first in itertools.product(args.seed, args.first):
                    measure(args, play, case, image, seed, first, prior)


if __name__ == "__main__":
    main()
