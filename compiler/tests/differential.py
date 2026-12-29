#!/usr/bin/env python3
"""Cross-check common C++ programs against native compilers and advcc.

Use only the trusted fixtures here. Native execution has no VM sandbox.
Run e.g. --advcc build/compiler/advcc --cxx g++ --cxx clang++ --suite all.
Cases run concurrently and are reported in suite, file and seed order.
"""
from __future__ import annotations

import argparse
import json
from collections import deque
from collections.abc import Callable, Iterable, Iterator
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing
from dataclasses import dataclass, field
from functools import partial
import math
import operator
import os
from pathlib import Path
import random
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
from typing import NamedTuple, Optional

import native_cache

CORPUS = Path(__file__).resolve().parent / "corpus"
DEFAULT_SEED = 0xADCC
ASSERTION_SUITES = {"chibicc", "llvm", "llvm_opt", "llvm_kernels"}
NEW_SUITES = {"allocator", "allocation", "class_forward", "vector", "ownership", "string",
              "tree", "hash", "adapters", "erasure", "llvm", "range_algorithms", "range_reductions",
              "range_containers"}
LIBRARY = CORPUS.parent.parent / "stdlib"
SUITES = sorted(d.name for d in CORPUS.iterdir() if d.is_dir() and any(d.glob("*.cpp")))

# main() is renamed in each fixture, not in this driver. Returning a negative
# result or one above 255 must not be truncated by the OS process exit status.
DRIVER = """\
#include <cstdio>
int advcc_test_main();
int main() {
    std::printf("%d\\n", advcc_test_main());
}
"""


def generated_program(seed: int) -> tuple[str, int]:
    """Generate bounded, pure C++ expressions and evaluate the same tree in Python."""
    rng = random.Random(seed)
    ops = {"+": operator.add, "*": operator.mul, "&": operator.and_, "|": operator.or_,
           "^": operator.xor, "/": operator.floordiv, "%": operator.mod,
           "<<": operator.lshift, ">>": operator.rshift, "-": operator.sub}

    def expr(depth: int) -> tuple[str, Callable[[int, int], int]]:
        if depth == 0 or rng.randrange(6) == 0:
            term = rng.choice(("x", "y", str(rng.randrange(127))))
            return term, lambda x, y: x if term == "x" else y if term == "y" else int(term)
        left, a = expr(depth - 1)
        right, b = expr(depth - 1)
        op = rng.choice(tuple(ops))
        if op in ("/", "%"):
            right = f"({right} + 1)"
        elif op in ("<<", ">>"):
            right = f"({right} & 7)"
        elif op == "-":
            left = f"({left} + 127)"

        def evaluate(x, y):
            lhs, rhs = a(x, y), b(x, y)
            if op in ("/", "%"):
                rhs += 1
            elif op in ("<<", ">>"):
                rhs &= 7
            elif op == "-":
                lhs += 127
            return ops[op](lhs, rhs) % 127

        return f"(({left} {op} {right}) % 127)", evaluate

    # x and y are 0..126 at each iteration. The largest shift is 126 << 7.
    left, right, yes, no = expr(2), expr(2), expr(3), expr(3)
    x, y, count = rng.randrange(127), rng.randrange(127), rng.randrange(5, 16)
    source = f"""\
int step(int x, int y) {{
    if ({left[0]} < {right[0]}) return {yes[0]};
    return {no[0]};
}}

int main() {{
    int x = {x};
    int y = {y};
    int i = 0;
    while (i < {count}) {{
        int next = step(x, y);
        y = (x + y + i) % 127;
        x = next;
        i = i + 1;
    }}
    return x * 127 - y;
}}
"""
    for i in range(count):
        step = yes if left[1](x, y) < right[1](x, y) else no
        x, y = step[1](x, y), (x + y + i) % 127
    return source, x * 127 - y


def generate(seed: int) -> str:
    return generated_program(seed)[0]


def invoke(args: list[str], timeout: float) -> subprocess.CompletedProcess[str]:
    try:
        return subprocess.run(args, capture_output=True, text=True, errors="replace", timeout=timeout)
    except (OSError, subprocess.TimeoutExpired) as e:
        raise RuntimeError(f"{shlex.join(args)}\n{e}") from e


def execute(args: list[str], timeout: float) -> str:
    proc = invoke(args, timeout)
    if proc.returncode:
        raise RuntimeError(
            f"{shlex.join(args)} exited with {proc.returncode}\n{proc.stdout}{proc.stderr}"
        )
    return proc.stdout.strip()


def output(args: list[str], timeout: float) -> int:
    value = execute(args, timeout)
    if not re.fullmatch(r"-?[0-9]+", value):
        raise RuntimeError(f"{shlex.join(args)} produced unexpected stdout {value!r}")
    return int(value)


class Fixture(NamedTuple):
    name: str
    path: Path
    standard: str
    expected: Optional[int] = None


def fixtures(suites: list[str], temp: Path, seed: int, generated: int) -> Iterator[Fixture]:
    for suite in suites:
        for path in sorted((CORPUS / suite).glob("*.cpp")):
            name = path.relative_to(CORPUS).as_posix()
            modern = ("vector", "ownership", "string", "tree", "hash", "adapters",
                      "range_algorithms", "llvm", "modern", "constraints", "bit", "views", "string_view", "constant_pointers",
                      "constant_lambdas", "constant_captures")
            standard = "c++20" if suite in modern or name == "stdlib/bit.cpp" else "c++17"
            if (suite in ("expected", "cpp23", "erasure", "range_reductions", "range_containers")
                    or name == "adapters/guides.cpp"):
                standard = "c++23"
            yield Fixture(name, path, standard)
        if suite == "basic":
            for i in range(generated):
                path = temp / f"generated_{seed + i}.cpp"
                source, expected = generated_program(seed + i)
                path.write_bytes(source.encode("utf-8"))
                yield Fixture(path.name, path, "c++17", expected)


class Driver(NamedTuple):
    compiler: str
    obj: str
    native_expected: bool
    explicit_this: bool
    alias_ctad: bool
    key: str


def prepare(args: argparse.Namespace, temp: Path) -> list[Driver]:
    """Build one read-only driver object per compiler before starting workers."""
    driver = temp / "driver.cpp"
    driver.write_text(DRIVER, encoding="utf-8")
    # Clang may find libstdc++'s <expected> without exposing its declarations.
    # Probe an actual type, without suppressing errors from test programs.
    probe = temp / "expected_support.cpp"
    if "expected" in args.suite:
        probe.write_text("#include <expected>\nstd::expected<int, int> probe;\n", encoding="utf-8")
    # There is no header fallback for explicit object parameters. Probe
    # the syntax independently, never interpret a fixture failure as a skip.
    explicit = temp / "explicit_support.cpp"
    if "cpp23" in args.suite:
        explicit.write_text("struct T { void f(this T&); };\n", encoding="utf-8")
    # Native containers are classes. Some equivalent script containers
    # are aliases and need C++20 alias-template deduction as an extra step.
    alias = temp / "alias_support.cpp"
    check_alias = "modern" in args.suite or (
        args.check_headers and any(s in args.suite for s in ("vector", "tree")))
    if check_alias:
        alias.write_text("template<class T, bool> struct Box { Box(T); };\n"
                         "template<class T> using Alias = Box<T, false>;\n"
                         "Alias probe(1);\n", encoding="utf-8")
    drivers = []
    for i, cxx in enumerate(args.cxx):
        native_expected = True
        if "expected" in args.suite:
            proc = invoke([cxx, "-std=c++23", "-fsyntax-only", str(probe)], args.timeout)
            if proc.returncode:
                native_expected = False
                print(f"{cxx}: native std::expected unavailable, checking the script header only")
        explicit_this = True
        if "cpp23" in args.suite:
            proc = invoke([cxx, "-std=c++23", "-pedantic-errors", "-fsyntax-only", str(explicit)], args.timeout)
            explicit_this = proc.returncode == 0
            if not explicit_this:
                print(f"{cxx}: explicit object parameters unavailable, excluding this compiler for cpp23/explicit_*")
        alias_ctad = True
        if check_alias:
            proc = invoke([cxx, "-std=c++20", "-pedantic-errors", "-fsyntax-only", str(alias)], args.timeout)
            alias_ctad = proc.returncode == 0
        obj = str(temp / f"driver_{i}.o")
        execute([cxx, "-std=c++17", "-c", str(driver), "-o", obj], args.timeout)
        key = ""
        if args.native_cache:
            key = native_cache.compiler_key(cxx, execute([cxx, "--version"], args.timeout),
                                            execute([cxx, "-dumpmachine"], args.timeout), DRIVER)
        drivers.append(Driver(cxx, obj, native_expected, explicit_this, alias_ctad, key))
    return drivers


@dataclass
class Result:
    case: Fixture
    outputs: dict[str, int] = field(default_factory=dict)
    checked_headers: bool = False
    excluded: list[str] = field(default_factory=list)
    excluded_headers: list[str] = field(default_factory=list)
    cached: int = 0
    error: str = ""


def compare_native(args: argparse.Namespace, work: Path, result: Result, drivers: list[Driver]) -> None:
    path, standard = result.case.path, result.case.standard
    # Native <new> supplies the platform allocation operators. Keep all
    # script headers out of the driver's own translation unit.
    check_headers = bool(
        args.check_headers and path.parent.name not in ("allocation", "allocator")
        and re.search(r"^\s*#\s*include\s*<", path.read_text(encoding="utf-8"), re.MULTILINE)
    )
    flags = ["-pedantic-errors", "-fno-fast-math", "-ffp-contract=off"]
    if args.ubsan:
        flags.extend(["-fsanitize=undefined", "-fno-sanitize-recover=undefined"])
    for i, (cxx, obj, native_expected, explicit_this, alias_ctad, key) in enumerate(drivers):
        if ((not explicit_this and result.case.name.startswith("cpp23/explicit_"))
                or (not alias_ctad and result.case.name.startswith("modern/alias_deduction"))):
            result.excluded.append(cxx)
            continue
        use_native = path.parent.name != "expected" or native_expected
        variants = [("", [])] if use_native else []
        if (check_headers and not alias_ctad and path.parent.name in ("vector", "tree")
                and path.stem.startswith("alias_deduction")):
            result.excluded_headers.append(cxx)
        elif check_headers or not use_native:
            variants.append((" (script headers)", ["-nostdinc++", "-I", str(LIBRARY)]))
            result.checked_headers = True
        for j, (label, extra) in enumerate(variants):
            native = str(work / f"native-{i}-{j}.exe")
            options = ["-std=" + standard, "-O2", *flags, *extra, "-Dmain=advcc_test_main"]
            command = [cxx, *options, str(path), obj, "-o", native]
            oracle = None
            if args.native_cache:
                oracle = native_cache.Oracle(args.native_cache, key, result.case.name, path, options)
                cached = oracle.read()
                if cached is not None:
                    result.cached += 1
                    result.outputs[cxx + label] = cached
                    continue
                depfile = work / "headers.d"
                command.extend(["-MD", "-MF", str(depfile), "-MT", "advcc_oracle"])
            execute(command, args.timeout)
            result.outputs[cxx + label] = output([native], args.timeout)
            if oracle:
                oracle.write(depfile, result.outputs[cxx + label])
    if result.case.expected is not None:
        result.outputs["Python"] = result.case.expected
    if len(set(result.outputs.values())) > 1:
        raise RuntimeError("reference results disagree")
    if path.parent.name in ASSERTION_SUITES and any(result.outputs.values()):
        raise RuntimeError("native result failed an upstream assertion")


def vm_flags(case: Fixture) -> tuple[list[str], list[str]]:
    """Share runtime dependencies and stack overrides with the device runner."""
    libs = ["-lnew"] if case.path.parent.name in NEW_SUITES else []
    large = {"llvm_kernels/matrix.cpp", "arrays/flat_matrix.cpp", "arrays/large.cpp", "arrays/defaults.cpp",
             "tail_opt/diamond.cpp", "callback_opt/forward.cpp", "propagate/recursive.cpp"}
    return (["--stack-words", "6144"] if case.name in large else []), libs


def compare_vm(args: argparse.Namespace, work: Path, result: Result) -> None:
    path = str(result.case.path)
    headers = ["-nostdinc++", "-I", str(LIBRARY)]
    stack, libs = vm_flags(result.case)
    for opt in ("-O0", "-O1", "-O2"):
        primary = work / f"primary{opt}.advm"
        extra = [*headers, "-o", str(primary)] if args.compare_advcc else []
        result.outputs[f"advcc {opt}"] = output([args.advcc, opt, "--run", *stack, *extra, path, *libs], args.timeout)
        if args.compare_advcc:
            other = work / f"other{opt}.advm"
            execute([args.compare_advcc, opt, *stack, *headers, "-o", str(other), path, *libs], args.timeout)
            a, b = primary.read_bytes(), other.read_bytes()
            if a != b:
                first = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
                raise RuntimeError(f"{opt} ADVM differs at byte {first} ({len(a)}/{len(b)} bytes)")
    if len(set(result.outputs.values())) != 1:
        raise RuntimeError("advcc result mismatch")


def check(args: argparse.Namespace, temp: Path, drivers: list[Driver], case: Fixture) -> Result:
    result = Result(case)
    try:
        with tempfile.TemporaryDirectory(dir=temp) as directory:
            work = Path(directory)
            compare_native(args, work, result, drivers)
            if args.device_results:
                record = args.device_cases.get(case.name)
                if (not isinstance(record, dict) or type(record.get("value")) is not int or
                        record.get("source") != native_cache.fingerprint(case.path)):
                    raise RuntimeError(f"missing, malformed or stale {args.targets} result")
                result.outputs[f"{args.targets} -O0/-O1/-O2"] = record["value"]
                if len(set(result.outputs.values())) != 1:
                    raise RuntimeError(f"{args.targets} disagrees with native result")
            elif not args.native_only:
                compare_vm(args, work, result)
    except (OSError, RuntimeError) as e:
        result.error = str(e)
    return result


def ordered(cases: Iterable[Fixture], worker: Callable[[Fixture], Result], jobs: int) -> Iterator[Result]:
    if jobs == 1:
        yield from map(worker, cases)
        return
    # Executor.map eagerly consumes the entire input on Python 3.9. Keep a
    # bounded window so a slow fixture need not stall every other worker.
    pool = ThreadPoolExecutor(max_workers=jobs)
    pending = deque()
    try:
        for case in cases:
            pending.append(pool.submit(worker, case))
            if len(pending) >= 4 * jobs:
                yield pending.popleft().result()
        while pending:
            yield pending.popleft().result()
    finally:
        # Finish running commands before the driver directory is removed.
        pool.shutdown(wait=True, cancel_futures=True)


def run(args: argparse.Namespace, temp: Path) -> int:
    if args.native_cache:
        args.native_cache.mkdir(parents=True, exist_ok=True)
    if args.device_results:
        try:
            data = json.loads(args.device_results.read_text(encoding="utf-8"))
            if data["schema"] != 1 or not isinstance(data["cases"], dict):
                raise ValueError("invalid schema")
            targets = data.get("targets", ["Android"])  # Original schema-1 reports were tablet only.
            if (not isinstance(targets, list) or not targets or
                    any(t not in ("Linux", "peer", "Wine", "Android") for t in targets)):
                raise ValueError("invalid target list")
            args.targets = "/".join(targets)
            args.device_cases = data["cases"]
        except (KeyError, ValueError, TypeError) as e:
            raise RuntimeError(f"invalid corpus results: {e}") from e
    worker = partial(check, args, temp, prepare(args, temp))
    cases = fixtures(args.suite, temp, args.seed, args.generated)
    if args.case:
        selected = set(args.case)
        cases = (case for case in cases if case.name in selected)
    failed = total = checked = cached = skipped = vm_only = 0
    with closing(ordered(cases, worker, args.jobs)) as results:
        for result in results:
            name, path = result.case.name, result.case.path
            total += 1
            checked += result.checked_headers
            cached += result.cached
            if result.excluded_headers:
                print(f"SKIP script headers {name} (alias CTAD): {', '.join(result.excluded_headers)}")
            if result.excluded:
                print(f"SKIP native {name}: {', '.join(result.excluded)}")
                if not result.error and len(result.excluded) == len(args.cxx):
                    if args.native_only:
                        skipped += 1
                        continue
                    vm_only += 1
            if result.error:
                failed += 1
                sys.stdout.flush()
                print(f"FAIL {name}\n{result.error}\ncollected results {result.outputs}", file=sys.stderr)
                if path.parent == temp:
                    print(path.read_text(encoding="utf-8"), file=sys.stderr)
                if not args.keep_going:
                    break
            elif args.verbose:
                print(f"PASS {name} {result.outputs}")
    if args.check_headers:
        print(f"{checked} cases also compiled against the script headers")
    if args.native_cache:
        print(f"{cached} native results reused from cache")
    mode = "native-only" if args.native_only else "advcc -O0, -O1, -O2"
    if args.device_results:
        mode = f"{args.targets} -O0, -O1, -O2"
    if skipped:
        print(f"Skipped without a compatible native compiler: {skipped}")
    if vm_only:
        print(f"VM levels only, no native oracle: {vm_only}")
    tested = total - skipped
    print(f"{tested - failed}/{tested} cases passed ({mode}, {', '.join(args.cxx)})")
    return int(failed > 0 or tested == 0)


def default_jobs() -> int:
    try:
        cpus = len(os.sched_getaffinity(0))
    except (AttributeError, OSError):
        cpus = os.cpu_count() or 1
    return min(4, max(1, cpus))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--advcc", default="advcc", help="advcc executable")
    parser.add_argument("--cxx", action="append", help="native C++ compiler (repeatable, default g++)")
    parser.add_argument("--suite", action="append", choices=[*SUITES, "all"], help="repeatable, default basic")
    parser.add_argument("--case", action="append", metavar="SUITE/FILE.cpp",
                        help="select a fixed corpus file instead of a suite (repeatable)")
    parser.add_argument("--native-only", action="store_true", help="validate only the native oracles")
    parser.add_argument("--native-cache", type=Path, help="cache integer native results with compiler dependencies")
    parser.add_argument("--device-results", "--corpus-results", type=Path,
                        help="compare saved VM results instead of running local advcc")
    parser.add_argument("--compare-advcc", "--peer-advcc", metavar="EXE",
                        help="also compare each ADVM image against a second build of the compiler")
    parser.add_argument("--check-headers", action="store_true",
                        help="also test script library headers under each native compiler")
    parser.add_argument("--ubsan", action="store_true", help="instrument the native fixtures for UB")
    parser.add_argument("--seed", type=lambda x: int(x, 0), default=DEFAULT_SEED, help="first generator seed")
    parser.add_argument("--generated", type=int,
                        help="extra cases in basic (default 8, or 0 with --device-results or --case)")
    parser.add_argument("--jobs", type=int, default=default_jobs(), metavar="N",
                        help="parallel fixtures (default %(default)s, 1 runs serially)")
    parser.add_argument("--timeout", type=float, default=20.0, help="seconds per subprocess")
    parser.add_argument("--verbose", action="store_true")
    parser.add_argument("--keep-going", action="store_true", help="report failures and run remaining cases")
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("jobs must be positive")
    if args.generated is None:
        args.generated = 0 if args.device_results or args.case else 8
    elif args.generated and (args.case or (args.suite and not {"basic", "all"}.intersection(args.suite))):
        parser.error("--generated requires the basic suite and cannot be used with --case")
    if not math.isfinite(args.timeout) or args.timeout <= 0 or args.generated < 0:
        parser.error("timeout must be positive and generated count must be nonnegative")
    args.cxx = list(dict.fromkeys(args.cxx or ["g++"]))
    if args.device_results and (args.compare_advcc or args.native_only):
        parser.error("--device-results is incompatible with --compare-advcc and --native-only")
    if args.compare_advcc and args.native_only:
        parser.error("--compare-advcc/--peer-advcc requires advcc execution")
    tools = [] if args.native_only or args.device_results else [args.advcc]
    if args.compare_advcc:
        tools.append(args.compare_advcc)
    for command in args.cxx + tools:
        if not shutil.which(command):
            parser.error(f"compiler unavailable: {command}")
    if args.case:
        if args.suite:
            parser.error("--case and --suite cannot be combined")
        args.suite = []
        for name in args.case:
            suite, _, file = name.partition("/")
            if (suite not in SUITES or "/" in file or "\\" in file or not file.endswith(".cpp")
                    or not (CORPUS / suite / file).is_file()):
                parser.error(f"unknown corpus case: {name}")
            args.suite.append(suite)
    args.suite = list(dict.fromkeys(args.suite or ["basic"]))
    if "all" in args.suite:
        args.suite = SUITES
    with tempfile.TemporaryDirectory(prefix="advcc-diff-") as directory:
        try:
            return run(args, Path(directory))
        except (OSError, RuntimeError) as e:
            print(e, file=sys.stderr)
            return 1


if __name__ == "__main__":
    sys.exit(main())
