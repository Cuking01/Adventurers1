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
    "ice": (107, 31000, 67000),
    "three": (308, 480000, 1200000),
    "five": (278, 750000, 2180000),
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


def main():
    bin_dir, runner = sys.argv[1:]
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run([sys.executable, "-B", ROOT / "tools/strategy-bench.py",
                        "--bin", bin_dir, "--runner", runner, "--out", tmp, "--case", *LIMITS], check=True)
        for case, (count, cpp, ts) in LIMITS.items():
            check(runner, Path(tmp), case, f"{case}-cpp-O2", count, cpp)
            check(runner, Path(tmp), case, f"{case}-ts-O2-gc16", count, ts)
        # The unoptimized allocator and example SDK together used to
        # exhaust the default stack even on the very first decision.
        subprocess.run([sys.executable, "-B", ROOT / "tools/strategy-bench.py",
                        "--bin", bin_dir, "--runner", runner, "--out", tmp, "--case", "mixed", "copper",
                        "--lang", "ts", "--gc", "16", "32", "--level", "0", "--default-stack"], check=True)


if __name__ == "__main__":
    main()
