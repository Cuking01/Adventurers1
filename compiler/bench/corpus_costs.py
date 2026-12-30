#!/usr/bin/env python3
"""Summarize or compare corpus, stateful strategy and TS execution reports.

This measures VM instructions and chargeable work. It does not measure
interpreter throughput. Lower numbers are better in all columns.
"""
from __future__ import annotations

import argparse
import heapq
import json
from pathlib import Path
import re
import sys

FIELDS = ("instructions", "max_slots", "init_cost", "decision_cost")
STRATEGIES = "advcc-strategies-1"
MANAGED = "advtsc-images-1"
COLLECTORS = ("gc16", "gc32")


def digest(value) -> bool:
    return isinstance(value, str) and re.fullmatch("[0-9a-f]{64}", value) is not None


def sequence(values, count: int) -> bool:
    return (isinstance(values, list) and len(values) == count and
            all(type(v) is int and 0 <= v < 1 << 64 for v in values))


def managed_cases(path: Path, data: dict) -> dict:
    """Group all six variants before comparing the same case on different runs."""
    images = data["images"]
    if not isinstance(images, dict) or not images or "cases" in data:
        raise ValueError(f"{path}: expected a nonempty TS image report")
    cases = {}
    for tag, row in images.items():
        match = re.fullmatch(r"(.+) -O([012]) (gc16|gc32)", tag)
        if not match or not isinstance(row, dict):
            raise ValueError(f"{path}: invalid TS image {tag}")
        name, level, gc = match.groups()
        if not all(digest(row.get(key)) for key in ("advo", "advm")):
            raise ValueError(f"{path}: invalid object or image hash in {tag}")
        results = row.get("results")
        if not isinstance(results, list) or not results or not all(
                isinstance(v, str) and re.fullmatch(r"-?[0-9]+", v) for v in results):
            raise ValueError(f"{path}: invalid TS results in {tag}")
        case = cases.setdefault(name, {"advo": row["advo"], "results": results})
        if case["advo"] != row["advo"] or case["results"] != results:
            raise ValueError(f"{path}: inconsistent TS object or results in {tag}")
        if (not sequence(row.get("decisions"), len(results)) or
                any(type(row.get(key)) is not int or row[key] < 0
                    for key in ("instructions", "functions", "globals", "initialization"))):
            raise ValueError(f"{path}: invalid TS costs in {tag}")
        turns = row["decisions"]
        total = sum(turns)
        case.setdefault(gc, [None] * 3)[int(level)] = dict(
            instructions=row["instructions"], functions=row["functions"], globals=row["globals"],
            init_cost=row["initialization"], decision_costs=turns, decision_cost=total,
            peak_decision=max(turns), total_cost=total + row["initialization"])
    for name, case in cases.items():
        if any(gc not in case or None in case[gc] for gc in COLLECTORS):
            raise ValueError(f"{path}: missing TS image for {name}")
    if "support" in data or "fixtures" in data:
        fixtures = data.get("fixtures")
        if (not digest(data.get("support")) or not isinstance(fixtures, dict) or
                fixtures.keys() != cases.keys() or not all(map(digest, fixtures.values()))):
            raise ValueError(f"{path}: invalid TS fixture profile")
        for name, case in cases.items():
            case["source"] = fixtures[name]
    return {"schema": MANAGED, "support": data.get("support"), "cases": cases}


def read(path: Path) -> dict:
    data = json.loads(path.read_bytes())
    if not isinstance(data, dict):
        raise ValueError(f"{path}: unsupported result format")
    strategies = data.get("schema") == STRATEGIES
    if strategies:
        if any(type(data.get(k)) is not int or data[k] <= 0 for k in ("turns", "stack")):
            raise ValueError(f"{path}: invalid strategy profile")
    elif type(data.get("schema")) is not int or data["schema"] != 1:
        raise ValueError(f"{path}: unsupported result format")
    elif "images" in data:
        return managed_cases(path, data)
    cases = data.get("cases")
    if not isinstance(cases, dict) or not cases:
        raise ValueError(f"{path}: expected at least one case")
    for name, case in cases.items():
        if not isinstance(case, dict) or not digest(case.get("source")):
            raise ValueError(f"{path}: invalid source in {name}")
        if strategies:
            if not sequence(case.get("results"), data["turns"]):
                raise ValueError(f"{path}: invalid decision results in {name}")
        elif type(case.get("value")) is not int:
            raise ValueError(f"{path}: invalid source or return value in {name}")
        levels = case.get("levels")
        if not isinstance(levels, list) or len(levels) != 3 or not all(isinstance(r, dict) for r in levels):
            raise ValueError(f"{path}: missing or invalid costs for {name}, use --device-batch")
        for row in levels:
            if strategies:
                if not sequence(row.get("decision_costs"), data["turns"]):
                    raise ValueError(f"{path}: invalid decision costs in {name}")
                row["decision_cost"] = sum(row["decision_costs"])
                row["peak_decision"] = max(row["decision_costs"])
            if not all(type(row.get(f)) is int and row[f] >= 0 for f in FIELDS):
                raise ValueError(f"{path}: missing or invalid costs for {name}, use --device-batch")
        if "support" in data and (not digest(data["support"]) or type(case.get("new")) is not bool
                                 or type(case.get("stack_words")) is not int or case["stack_words"] < 0):
            raise ValueError(f"{path}: invalid fixture profile in {name}")
    return data


def matching(base: dict, now: dict, common: bool, allow_support: bool) -> list[str]:
    if base["schema"] != now["schema"]:
        raise ValueError("cannot mix single-call, stateful strategy and TS reports")
    if base["schema"] == STRATEGIES:
        if base["stack"] != now["stack"] or base["turns"] != now["turns"]:
            raise ValueError("strategy stack or decision count differs")
    elif not base.get("support") or base.get("support") != now.get("support"):
        if not allow_support:
            raise ValueError("support files differ or lack hashes, use --allow-support-changes "
                             "for an end-to-end comparison")
        print("Warning: library or auxiliary inputs differ or could not be checked.", file=sys.stderr)
    old, new = base["cases"], now["cases"]
    keys = ("source", "stack_words", "new")
    if base["schema"] == MANAGED and not (base["support"] and now["support"]):
        # Older TS reports have no invocation or source manifest. Even when
        # explicitly enabled, only compare identical managed input objects.
        keys = ("advo",)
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
        if base["schema"] in (STRATEGIES, MANAGED):
            if len(old[name]["results"]) != len(new[name]["results"]):
                raise ValueError(f"{name}: decision count differs")
            for i, (a, b) in enumerate(zip(old[name]["results"], new[name]["results"])):
                if a != b:
                    raise ValueError(f"{name}: result changed at decision {i} from {a} to {b}")
        elif old[name]["value"] != new[name]["value"]:
            raise ValueError(f"{name}: result changed from {old[name]['value']} to {new[name]['value']}")
    return names


def compare_turns(current, baseline, names, old_level, new_level, top, label, group) -> bool:
    better = worse = 0
    largest = []
    for name in names:
        old = baseline["cases"][name][group][old_level]["decision_costs"]
        new = current["cases"][name][group][new_level]["decision_costs"]
        for turn, (a, b) in enumerate(zip(old, new)):
            if a > b:
                better += 1
            elif b > a:
                worse += 1
                heapq.heappush(largest, (b - a, name, turn, a, b))
                if len(largest) > top:
                    heapq.heappop(largest)
    print(f"{label} individual decisions   improved {better}   regressed {worse}")
    for delta, name, turn, a, b in sorted(largest, reverse=True):
        print(f"    +{delta} {name} at decision {turn} ({a} -> {b})")
    return worse > 0


def report(current: dict, baseline: dict | None, names: list[str], top: int, levels=None) -> bool:
    if current["schema"] == MANAGED:
        print(f"{len(names)} TS cases, per-collector totals including per-case decision peaks")
        fields = ("instructions", "functions", "globals", "init_cost", "decision_cost",
                  "peak_decision", "total_cost")
        regression = False
        for gc in COLLECTORS:
            regression |= report_group(current, baseline, names, top, levels, gc, fields)
        return regression
    print(f"{len(names)} cases, per-level totals (max_slots is summed across cases)")
    fields = FIELDS
    if current["schema"] == STRATEGIES:
        fields += ("peak_decision",)
        print(f"{current['turns']} decisions per case, peaks are per-case maxima")
    return report_group(current, baseline, names, top, levels, "levels", fields)


def report_group(current, baseline, names, top, levels, group, fields) -> bool:
    regression = False
    if levels:
        baseline = current
    for old_level, new_level in ([levels] if levels else [(i, i) for i in range(3)]):
        label = (f"-O{old_level} -> " if levels else "") + f"-O{new_level}"
        if group in COLLECTORS:
            label = f"{group} {label}"
        for field in fields:
            def values(run, level):
                return [run["cases"][n][group][level][field] for n in names]
            new = values(current, new_level)
            line = f"{label} {field:14s}"
            if baseline is None:
                print(f"{line} {sum(new):9d}   highest {max(new)}")
                continue
            old = values(baseline, old_level)
            changes = [(b - a, n, a, b) for a, b, n in zip(old, new, names)]
            worse = sorted((row for row in changes if row[0] > 0), reverse=True)
            better = sum(row[0] < 0 for row in changes)
            regression |= bool(worse)
            print(f"{line} {sum(old):9d} -> {sum(new):9d}   improved {better:4d}   regressed {len(worse):4d}")
            for delta, name, previous, value in worse[:top]:
                print(f"    +{delta} {name} ({previous} -> {value})")
        if baseline is not None and "peak_decision" in fields:
            regression |= compare_turns(current, baseline, names, old_level, new_level, top, label, group)
    return regression


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("current", type=Path, help="result JSON from a batch run")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--baseline", type=Path, help="compare each case with this JSON")
    mode.add_argument("--levels", type=int, choices=range(3), nargs=2, metavar=("OLD", "NEW"),
                      help="compare two optimization levels in the same report, such as --levels 1 2")
    parser.add_argument("--top", type=int, default=5, help="show up to N regressions per metric")
    parser.add_argument("--common", action="store_true", help="use only matching fixtures")
    parser.add_argument("--allow-support-changes", action="store_true",
                        help="include changes in libraries, or compare two pre-hash runs")
    parser.add_argument("--fail-on-regression", action="store_true",
                        help="return status 1 on any individual regression")
    args = parser.parse_args()
    if args.top < 0:
        parser.error("--top cannot be negative")
    if not args.baseline and (args.common or args.allow_support_changes):
        parser.error("comparison options require --baseline")
    if args.fail_on_regression and not (args.baseline or args.levels):
        parser.error("--fail-on-regression requires --baseline or --levels")
    try:
        current = read(args.current)
        base = read(args.baseline) if args.baseline else None
        names = (matching(base, current, args.common, args.allow_support_changes)
                 if base else sorted(current["cases"]))
        regressed = report(current, base, names, args.top, args.levels)
        return int(args.fail_on_regression and regressed)
    except (OSError, ValueError) as e:
        parser.error(str(e))


if __name__ == "__main__":
    raise SystemExit(main())
