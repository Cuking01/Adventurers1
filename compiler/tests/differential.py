#!/usr/bin/env python3
"""Cross-check common C++ programs against native compilers and advcc.

Use only the trusted fixtures here. Native execution has no VM sandbox.
Run e.g. --advcc build/compiler/advcc --cxx g++ --cxx clang++ --suite all.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import random
import re
import shlex
import shutil
import subprocess
import sys
import tempfile

CORPUS = Path(__file__).resolve().parent / "corpus"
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


def generate(seed: int) -> str:
    """Every subtree is bounded and pure. No assumption about int width."""
    rng = random.Random(seed)

    def expr(depth: int) -> str:
        if depth == 0 or rng.randrange(6) == 0:
            return rng.choice(("x", "y", str(rng.randrange(127))))
        left, right = expr(depth - 1), expr(depth - 1)
        op = rng.choice(("+", "*", "&", "|", "^", "/", "%", "<<", ">>", "-"))
        if op in ("/", "%"):
            right = f"({right} + 1)"
        elif op in ("<<", ">>"):
            right = f"({right} & 7)"
        elif op == "-":
            left = f"({left} + 127)"
        return f"(({left} {op} {right}) % 127)"

    # x and y are 0..126 at each iteration. The largest shift is 126 << 7.
    return f"""\
int step(int x, int y) {{
    if ({expr(2)} < {expr(2)}) return {expr(3)};
    return {expr(3)};
}}

int main() {{
    int x = {rng.randrange(127)};
    int y = {rng.randrange(127)};
    int i = 0;
    while (i < {rng.randrange(5, 16)}) {{
        int next = step(x, y);
        y = (x + y + i) % 127;
        x = next;
        i = i + 1;
    }}
    return x * 127 - y;
}}
"""


def execute(args: list[str], timeout: float) -> str:
    try:
        proc = subprocess.run(args, capture_output=True, text=True, errors="replace", timeout=timeout)
    except (OSError, subprocess.TimeoutExpired) as e:
        raise RuntimeError(f"{shlex.join(args)}\n{e}") from e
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


def fixtures(suites: list[str], temp: Path, seed: int, generated: int):
    for suite in suites:
        for path in sorted((CORPUS / suite).glob("*.cpp")):
            name = path.relative_to(CORPUS).as_posix()
            standard = "c++20" if suite in ("modern", "bit", "views", "string_view", "constant_pointers", "constant_lambdas", "constant_captures") or name == "stdlib/bit.cpp" else "c++17"
            if suite in ("expected", "cpp23"):
                standard = "c++23"
            yield name, path, standard
        if suite == "basic":
            for i in range(generated):
                path = temp / f"generated_{seed + i}.cpp"
                path.write_text(generate(seed + i), encoding="utf-8")
                yield path.name, path, "c++17"


def run(args: argparse.Namespace, temp: Path) -> int:
    driver = temp / "driver.cpp"
    driver.write_text(DRIVER, encoding="utf-8")
    flags = ["-pedantic-errors", "-fno-fast-math", "-ffp-contract=off"]
    if args.ubsan:
        flags.extend(["-fsanitize=undefined", "-fno-sanitize-recover=undefined"])
    drivers = []
    # Clang may find libstdc++'s <expected> without exposing its declarations.
    # Probe an actual type, without suppressing errors from test programs.
    missing_expected: set[str] = set()
    if "expected" in args.suite:
        probe = temp / "expected_support.cpp"
        probe.write_text("#include <expected>\nstd::expected<int, int> probe;\n", encoding="utf-8")
        for cxx in args.cxx:
            proc = subprocess.run([cxx, "-std=c++23", "-fsyntax-only", str(probe)],
                                  capture_output=True, timeout=args.timeout)
            if proc.returncode:
                missing_expected.add(cxx)
                print(f"{cxx}: native std::expected unavailable, checking the script header only")
    for i, cxx in enumerate(args.cxx):
        obj = temp / f"driver_{i}.o"
        execute([cxx, "-std=c++17", "-c", str(driver), "-o", str(obj)], args.timeout)
        drivers.append((cxx, str(obj)))

    library = CORPUS.parent.parent / "stdlib"
    failed = total = checked = 0
    for name, path, standard in fixtures(args.suite, temp, args.seed, args.generated):
        total += 1
        outputs: dict[str, int] = {}
        try:
            # Compile the fixture separately from the driver. Its private
            # headers must never be mixed with the host C++ standard library.
            # Native <new> supplies the platform allocation operators.
            check_headers = (args.check_headers and path.parent.name not in ("allocation", "allocator")
                             and re.search(r"^\s*#\s*include\s*<", path.read_text(encoding="utf-8"),
                                           re.MULTILINE))
            if check_headers:
                checked += 1
            for cxx, obj in drivers:
                native = str(temp / "native.exe")
                use_native = path.parent.name != "expected" or cxx not in missing_expected
                variants = [("", [])] if use_native else []
                if check_headers or not use_native:
                    variants.append((" (script headers)", ["-nostdinc++", "-I", str(library)]))
                for label, extra in variants:
                    command = [cxx, "-std=" + standard, "-O2", *flags, *extra,
                               "-Dmain=advcc_test_main", str(path), obj, "-o", native]
                    execute(command, args.timeout)
                    outputs[cxx + label] = output([native], args.timeout)
            if len(set(outputs.values())) != 1:
                raise RuntimeError("native compilers disagree")
            if path.parent.name == "chibicc" and any(outputs.values()):
                raise RuntimeError("native result failed an upstream assertion")
            if not args.native_only:
                for level in (0, 1, 2):
                    opt = f"-O{level}"
                    extra = []
                    if args.compare_advcc:
                        extra = ["-nostdinc++", "-I", str(library), "-o", str(temp / "primary.advm")]
                    outputs[f"advcc {opt}"] = output([args.advcc, opt, "--run", *extra, str(path)], args.timeout)
                    if args.compare_advcc:
                        other = temp / "other.advm"
                        execute([args.compare_advcc, opt, "-nostdinc++", "-I", str(library),
                                 "-o", str(other), str(path)], args.timeout)
                        a, b = (temp / "primary.advm").read_bytes(), other.read_bytes()
                        if a != b:
                            first = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y),
                                         min(len(a), len(b)))
                            raise RuntimeError(f"{opt} ADVM differs at byte {first} ({len(a)}/{len(b)} bytes)")
                if len(set(outputs.values())) != 1:
                    raise RuntimeError("advcc result mismatch")
            if args.verbose:
                print(f"PASS {name} {outputs}")
        except RuntimeError as e:
            failed += 1
            print(f"FAIL {name}\n{e}\ncollected results {outputs}", file=sys.stderr)
            if path.parent == temp:
                print(path.read_text(encoding="utf-8"), file=sys.stderr)
            if not args.keep_going:
                break
    if args.check_headers:
        print(f"{checked} cases also compiled against the script headers")
    mode = "native-only" if args.native_only else "advcc -O0, -O1, -O2"
    print(f"{total - failed}/{total} cases passed ({mode}, {', '.join(args.cxx)})")
    return int(failed > 0 or total == 0)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--advcc", default="advcc", help="advcc executable")
    parser.add_argument("--cxx", action="append", help="native C++ compiler (repeatable, default g++)")
    parser.add_argument("--suite", action="append", choices=[*SUITES, "all"], help="repeatable, default basic")
    parser.add_argument("--native-only", action="store_true", help="validate only the native oracles")
    parser.add_argument("--compare-advcc", metavar="EXE",
                        help="also compare each ADVM image against a second build of the compiler")
    parser.add_argument("--check-headers", action="store_true",
                        help="also test script library headers under each native compiler")
    parser.add_argument("--ubsan", action="store_true", help="instrument the native fixtures for UB")
    parser.add_argument("--seed", type=lambda x: int(x, 0), default=0xADCC, help="first generator seed")
    parser.add_argument("--generated", type=int, default=8, help="number of generated cases in basic")
    parser.add_argument("--timeout", type=float, default=20.0, help="seconds per subprocess")
    parser.add_argument("--verbose", action="store_true")
    parser.add_argument("--keep-going", action="store_true")
    args = parser.parse_args()
    if args.timeout <= 0 or args.generated < 0:
        parser.error("timeout must be positive and generated count must be nonnegative")
    args.cxx = list(dict.fromkeys(args.cxx or ["g++"]))
    if args.compare_advcc and args.native_only:
        parser.error("--compare-advcc requires advcc execution")
    tools = [] if args.native_only else [args.advcc]
    if args.compare_advcc:
        tools.append(args.compare_advcc)
    for command in args.cxx + tools:
        if not shutil.which(command):
            parser.error(f"compiler unavailable: {command}")
    args.suite = list(dict.fromkeys(args.suite or ["basic"]))
    if "all" in args.suite:
        args.suite = SUITES
    with tempfile.TemporaryDirectory(prefix="advcc-diff-") as directory:
        try:
            return run(args, Path(directory))
        except RuntimeError as e:
            print(e, file=sys.stderr)
            return 1


if __name__ == "__main__":
    sys.exit(main())
