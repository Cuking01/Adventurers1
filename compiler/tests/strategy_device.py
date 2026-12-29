"""Batch trusted stateful strategies on Android, then replay results without adb."""
from __future__ import annotations

import hashlib
import io
import json
from functools import lru_cache
from pathlib import Path
import re
import runpy
import tarfile

STACK = 4096
FORMAT = "advcc-strategies-1"
STDLIB = Path(__file__).resolve().parents[1] / "stdlib"


@lru_cache(maxsize=1)
def header_digest() -> bytes:
    # Include the same tree that is supplied to advcc_corpus. In particular,
    # changing an inline library implementation must invalidate old results.
    digest = hashlib.sha256()
    for file in sorted(STDLIB.rglob("*")):
        if file.is_file():
            digest.update(file.relative_to(STDLIB).as_posix().encode("utf-8") + b"\0")
            digest.update(hashlib.sha256(file.read_bytes()).digest())
    return digest.digest()


def digest(source: str) -> str:
    key = hashlib.sha256(source.encode("utf-8"))
    if "#include" in source:
        key.update(header_digest())
    return key.hexdigest()


def record(seed: int, source: str, turns: int, rows: list[str], expected: list[int] | None = None) -> dict:
    """Rows are ordered by optimization level, then turn within the same instance."""
    if len(rows) != turns * 3:
        raise RuntimeError(f"strategy {seed}: expected {turns * 3} rows, got {len(rows)}")
    if expected is not None and len(expected) != turns:
        raise RuntimeError(f"strategy {seed}: incomplete Python reference")
    results = []
    levels = []
    for level in range(3):
        costs = []
        for turn in range(turns):
            fields = rows[level * turns + turn].split()
            if len(fields) != 5 or not re.fullmatch(r"-?[0-9]+", fields[0]) or not all(
                    f.isascii() and f.isdecimal() for f in fields[1:]):
                raise RuntimeError(f"strategy {seed}: invalid -O{level} row at turn {turn}")
            value, instructions, slots, init, cost = map(int, fields)
            if not -(1 << 63) <= value < (1 << 63):
                raise RuntimeError(f"strategy {seed}: invalid signed word at turn {turn}")
            # advcc_corpus prints signed words. Generated decisions are uint64_t.
            value %= 1 << 64
            if level == 0:
                if expected is not None and value != expected[turn]:
                    raise RuntimeError(f"strategy {seed}: turn {turn} (zero-based) "
                                       f"Android={value:#018x}, Python={expected[turn]:#018x}")
                results.append(value)
            elif results[turn] != value:
                raise RuntimeError(f"strategy {seed}: turn {turn} (zero-based) "
                                   f"-O0={results[turn]}, -O{level}={value}")
            layout = (instructions, slots, init)
            if turn == 0:
                previous = layout
            elif previous != layout:
                raise RuntimeError(f"strategy {seed}: -O{level} layout changed at turn {turn}")
            costs.append(cost)
        levels.append(dict(instructions=instructions, max_slots=slots, init_cost=init, decision_costs=costs))
    return dict(source=digest(source), results=results, levels=levels)


def read(path: Path, turns: int) -> dict:
    report = json.loads(path.read_text(encoding="utf-8"))
    if (not isinstance(report, dict) or report.get("schema") != FORMAT or
            report.get("turns") != turns or report.get("stack") != STACK or
            not isinstance(report.get("cases"), dict)):
        raise RuntimeError("incompatible strategy report or --inputs mismatch")
    return report["cases"]


def replay(cases: dict, seed: int, source: str, turns: int) -> list[int]:
    row = cases.get(str(seed))
    if not isinstance(row, dict) or row.get("source") != digest(source):
        raise RuntimeError(f"missing or stale Android strategy {seed}")
    values = row.get("results")
    if (not isinstance(values, list) or len(values) != turns or
            any(type(x) is not int or not 0 <= x < 1 << 64 for x in values)):
        raise RuntimeError(f"malformed Android results for strategy {seed}")
    return values


def pack(path: Path, programs: dict[int, str]) -> None:
    with tarfile.open(path, "w") as archive:
        def add(name, text):
            data = text.encode("utf-8")
            entry = tarfile.TarInfo(name)
            entry.size = len(data)
            archive.addfile(entry, io.BytesIO(data))

        for seed, program in programs.items():
            add(f"strategy_{seed}.cpp", program)
        add("cases.txt", "".join(f"{STACK} 0 strategy_{s}.cpp\n" for s in programs))


def run(args, temp: Path, program_for, failure, oracle=None) -> int:
    root = Path(__file__).resolve().parents[2]
    targets = runpy.run_path(str(root / "tools/test-advcc-targets.py"))
    seeds = range(args.seed, args.seed + args.generated)
    bundle = temp / "cases.tar"
    programs = {s: program_for(s) for s in seeds}
    pack(bundle, programs)
    payload = [bundle]
    if any("#include" in program for program in programs.values()):
        payload.append(STDLIB)
    with targets["android"](args.android_dir, ["advcc_corpus"], temp, payload) as (invoke, _):
        invoke("/system/bin/tar", "-xf", "cases.tar")
        try:
            rows = invoke("advcc_corpus", "cases.txt", "--repeat", str(args.inputs),
                          timeout=args.timeout).splitlines()
        except RuntimeError as error:
            match = re.search(r"strategy_([0-9]+)\.cpp: ", str(error))
            if not match or int(match[1]) not in seeds:
                raise
            seed = int(match[1])
            failure(args, seed, programs[seed], str(error))
            return 1

    size = 3 * args.inputs
    if len(rows) != size * len(seeds):
        raise RuntimeError(f"incomplete strategy batch: {len(rows)} rows, expected {size * len(seeds)}")
    cases = {}
    for i, (seed, program) in enumerate(programs.items()):
        try:
            expected = oracle(seed, args.inputs) if oracle else None
            cases[str(seed)] = record(seed, program, args.inputs, rows[i * size:(i + 1) * size], expected)
        except RuntimeError as error:
            failure(args, seed, program, str(error))
            if not args.keep_going:
                return 1
    print(f"Android: {len(cases)}/{len(seeds)} strategies agree at -O0/-O1/-O2, "
          f"{args.inputs} decisions each, first seed {args.seed} (no native oracle)")
    if len(cases) != len(seeds):
        return 1
    if oracle:
        print("All decisions also match Python")
    if args.device_output:
        targets["write_report"](args.device_output, dict(schema=FORMAT, turns=args.inputs,
                                                         stack=STACK, cases=cases))
    return 0
