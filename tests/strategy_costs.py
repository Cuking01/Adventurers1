#!/usr/bin/env python3
"""Trace real team strategies and exercise their exact per-invocation budgets."""

from pathlib import Path
import re
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
# Seed 1, red first, -O2, gc16. Allow headroom for instruction scheduling.
# Keep decision counts fixed so that doing less work by ending a fight early
# doesn't qualify as an improvement.
LIMITS = {
    "ice": (107, 22000, 47000),
    "three": (308, 375000, 820000),
    "five": (278, 608000, 1440000),
}


def check(runner, directory, case, tag, count, limit):
    image = directory / f"{tag}.advm"
    run = directory / f"{tag}-1-red"
    keys = {"init_cost", "decision_cost", "decision_instructions", "decision_sys_extra", "stack", "capacity"}
    stats = {}
    for line in run.with_suffix(".stats").read_text(encoding="utf-8").splitlines():
        key, *fields = line.split()
        if key in keys:
            stats[key] = list(map(int, fields))
    calls, total, _, _, peak = stats["decision_cost"]
    insns = stats["decision_instructions"][1]
    extra = stats["decision_sys_extra"][1]
    if calls != count or not 0 < insns <= limit or not extra or total != insns + extra:
        raise AssertionError(f"{tag}: expected {count} decisions, <= {limit} instructions: {stats}")
    if not 0 < stats["stack"][0] <= stats["capacity"][0] == 512:
        raise AssertionError(f"{tag}: unexpected stack: {stats}")
    peak = max(peak, stats["init_cost"][-1])
    events = directory / "boundary.events"
    cmd = [runner, case, image, "--skills", ROOT / "core/heroes/skills.txt",
           "--seed", "1", "--first", "red", "--events", events, "--budget"]
    subprocess.run([*cmd, str(peak)], check=True, stdout=subprocess.DEVNULL)
    if events.read_bytes() != run.with_suffix(".events").read_bytes():
        raise AssertionError(f"{tag}: behavior changed at exact budget {peak}")
    result = subprocess.run([*cmd, str(peak - 1)], capture_output=True, text=True)
    if result.returncode != 2 or not re.search(r"^fault=1 ", result.stderr, re.MULTILINE):
        raise AssertionError(f"{tag}: expected budget fault at {peak - 1}: {result.stderr}")


def check_report(directory):
    # Reuse the real counters. The offline path must need neither a compiler
    # nor a runner, and must reject changed work before comparing its costs.
    ref = directory / "reference"
    ref.mkdir()
    stem = "ice-cpp-O2-1-red"
    stats, events = (directory / (stem + suffix) for suffix in (".stats", ".events"))
    (ref / stats.name).write_bytes(stats.read_bytes())
    (ref / events.name).write_bytes(events.read_bytes())
    command = [sys.executable, "-B", ROOT / "tools/strategy-bench.py", "--case", "ice",
               "--lang", "cpp", "--report", directory, "--reference", ref, "--hot", "2"]
    output = subprocess.check_output(command, text=True)
    if (output.count(" calls ") != 2 or "opcode " not in output or "SYS extra" not in output
            or "->" in output.splitlines()[0]):
        raise AssertionError(output)
    (ref / events.name).write_text("init 0\nend 0\n", encoding="utf-8")
    result = subprocess.run(command, text=True, capture_output=True)
    if not result.returncode or "event 2" not in result.stderr:
        raise AssertionError(result)


def check_gc_override(bin_dir, runner, directory):
    archives = directory / "alternate runtime"
    archives.mkdir()
    name = "libgc32.a"
    (archives / name).write_bytes((Path(bin_dir) / "lib" / name).read_bytes())
    out = directory / "replay"
    command = [sys.executable, "-B", ROOT / "tools/strategy-bench.py", "--bin", bin_dir,
               "--runner", runner, "--out", out, "--reference", directory, "--case", "ice",
               "--lang", "ts", "--gc-dir", archives, "--gc", "32"]
    # Validate the entire selection before compiling anything. The default
    # libgc16.a in the compiler directory would otherwise mask the omission.
    result = subprocess.run([*command, "16"], capture_output=True, text=True)
    if result.returncode != 2 or "libgc16.a" not in result.stderr or out.exists():
        raise AssertionError(result)
    subprocess.run(command, check=True, stdout=subprocess.DEVNULL)
    image = "ice-ts-O2-gc32.advm"
    if (out / image).read_bytes() != (directory / image).read_bytes():
        raise AssertionError("relocating the same GC archive changed the image")


def main():
    bin_dir, runner = sys.argv[1:]
    with tempfile.TemporaryDirectory() as tmp:
        # Exercise the unoptimized SDK and both collectors at the original
        # stack and budget. Reusing temporary slots must leave all actions
        # and observable system calls unchanged across optimization levels.
        subprocess.run([sys.executable, "-B", ROOT / "tools/strategy-bench.py",
                        "--bin", bin_dir, "--runner", runner, "--out", tmp, "--case",
                        *LIMITS, "mixed", "copper", "multi", "--gc", "16", "32",
                        "--level", "0", "2", "--default-stack"], check=True)
        check_report(Path(tmp))
        check_gc_override(bin_dir, runner, Path(tmp))
        for case, (count, cpp, ts) in LIMITS.items():
            check(runner, Path(tmp), case, f"{case}-cpp-O2", count, cpp)
            check(runner, Path(tmp), case, f"{case}-ts-O2-gc16", count, ts)


if __name__ == "__main__":
    main()
