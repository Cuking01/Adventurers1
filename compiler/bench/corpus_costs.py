#!/usr/bin/env python3
"""Summarize or compare --device-batch --device-output JSON files.

This measures VM instructions and chargeable work. It does not measure
interpreter throughput. Lower numbers are better in all four columns.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import sys

FIELDS = ("instructions", "max_slots", "init_cost", "decision_cost")


def digest(value) -> bool:
    return isinstance(value, str) and re.fullmatch("[0-9a-f]{64}", value) is not None


def read(path: Path) -> dict:
    data = json.loads(path.read_bytes())
    if not isinstance(data, dict) or type(data.get("schema")) is not int or data["schema"] != 1:
        raise ValueError(f"{path}: unsupported result format")
    cases = data.get("cases")
    if not isinstance(cases, dict) or not cases:
        raise ValueError(f"{path}: expected at least one case")
    for name, case in cases.items():
        if (not isinstance(case, dict) or not digest(case.get("source")) or
                type(case.get("value")) is not int):
            raise ValueError(f"{path}: invalid source or return value in {name}")
        levels = case.get("levels")
        if (not isinstance(levels, list) or len(levels) != 3 or
                not all(isinstance(row, dict) and all(type(row.get(f)) is int and row[f] >= 0
                                                      for f in FIELDS) for row in levels)):
            raise ValueError(f"{path}: missing or invalid costs for {name}, use --device-batch")
        if "support" in data and (not digest(data["support"]) or type(case.get("new")) is not bool
                                 or type(case.get("stack_words")) is not int or case["stack_words"] < 0):
            raise ValueError(f"{path}: invalid fixture profile in {name}")
    return data


def matching(base: dict, now: dict, common: bool, allow_support: bool) -> list[str]:
    if not base.get("support") or base.get("support") != now.get("support"):
        if not allow_support:
            raise ValueError("support files differ or lack hashes, use --allow-support-changes "
                             "for an end-to-end comparison")
        print("Warning: library or auxiliary inputs differ or could not be checked.", file=sys.stderr)
    old, new = base["cases"], now["cases"]
    keys = ("source", "stack_words", "new")
    names = sorted(n for n in old.keys() & new.keys()
                   if all(old[n].get(k) == new[n].get(k) for k in keys))
    if not names:
        raise ValueError("no matching cases with the same source and runtime profile")
    if len(names) != len(old) or len(names) != len(new):
        message = f"matched {len(names)} of {len(old)} baseline and {len(new)} new cases"
        if not common:
            raise ValueError(message + ", use --common to restrict the comparison")
        print(message)
    for name in names:
        if old[name]["value"] != new[name]["value"]:
            raise ValueError(f"{name}: result changed from {old[name]['value']} to {new[name]['value']}")
    return names


def report(current: dict, baseline: dict | None, names: list[str], top: int) -> bool:
    regression = False
    print(f"{len(names)} cases, per-level totals (max_slots is summed across cases)")
    for level in range(3):
        for field in FIELDS:
            def values(run):
                return [run["cases"][n]["levels"][level][field] for n in names]
            new = values(current)
            line = f"-O{level} {field:14s}"
            if baseline is None:
                print(f"{line} {sum(new):9d}   highest {max(new)}")
                continue
            old = values(baseline)
            changes = [(b - a, n, a, b) for a, b, n in zip(old, new, names)]
            worse = sorted((row for row in changes if row[0] > 0), reverse=True)
            better = sum(row[0] < 0 for row in changes)
            regression |= bool(worse)
            print(f"{line} {sum(old):9d} -> {sum(new):9d}   improved {better:4d}   regressed {len(worse):4d}")
            for delta, name, previous, value in worse[:top]:
                print(f"    +{delta} {name} ({previous} -> {value})")
    return regression


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("current", type=Path, help="result JSON from a batch run")
    parser.add_argument("--baseline", type=Path, help="compare each case with this JSON")
    parser.add_argument("--top", type=int, default=5, help="show up to N regressions per metric")
    parser.add_argument("--common", action="store_true", help="use only matching fixtures")
    parser.add_argument("--allow-support-changes", action="store_true",
                        help="include changes in libraries, or compare two pre-hash runs")
    parser.add_argument("--fail-on-regression", action="store_true",
                        help="return status 1 on any individual regression")
    args = parser.parse_args()
    if args.top < 0:
        parser.error("--top cannot be negative")
    if not args.baseline and (args.common or args.allow_support_changes or args.fail_on_regression):
        parser.error("comparison options require --baseline")
    try:
        current = read(args.current)
        base = read(args.baseline) if args.baseline else None
        names = (matching(base, current, args.common, args.allow_support_changes)
                 if base else sorted(current["cases"]))
        regressed = report(current, base, names, args.top)
        return int(args.fail_on_regression and regressed)
    except (OSError, ValueError) as e:
        parser.error(str(e))


if __name__ == "__main__":
    raise SystemExit(main())
