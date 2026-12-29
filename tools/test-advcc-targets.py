#!/usr/bin/env python3
"""Run prebuilt advcc tests on Linux, Wine and Android and exchange ADVM images."""
from __future__ import annotations

import argparse
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import re
import runpy
import shlex
import shutil
import subprocess
import sys
import tarfile
import tempfile
from typing import Callable


ROOT = Path(__file__).resolve().parent.parent
TESTS = ("source", "cpp", "diagnostics", "ir", "simplify", "image", "backend", "promote",
         "inline", "combine", "cfg", "scalarize", "licm", "unroll", "memory", "ranges", "link", "object", "prune", "dispatch", "propagate", "runtime", "host", "bench")
LEVELS = (0, 1, 2)
SOURCE = """#include "weights.hpp"
unsigned pattern = 0x123456789abcdef0u;
double scale = 1.25;
int initial() { return 10; }
int state = initial();
void init() { state += 3; }
struct Config { int bonus = 1; };
struct Rule { virtual int score(int x) const = 0; };
struct Weighted final : Config, Rule {
    int score(int x) const override { return (int)(scale * x) + bonus - 1; }
};
template<class T>
decltype(auto) pass(T&& value) {
    return static_cast<T&&>(value);
}
template<class F, int N>
int total(int (&slots)[N], F weight) {
    int value = 0;
    for (int item : slots) value += weight(item);
    return value;
}
int decide(int x) {
    int values[COUNT] = {x, -2, 1};
    Weighted rule;
    const Rule& active = rule;
    int sign = 1;
    int sum = total(pass(values), [sign](int v){return sign * v;});
    state += active.score(sum);
    return state - (int)(pattern & 255u);
}
"""
SCRIPT_CASES = {
    "vectors": ("vectors.cpp", "209\n314\n419\n"),
    "library": ("library.cpp", "9\n17\n25\n"),
    "templates": ("templates.cpp", "4\n1\n-1\n"),
    "rotation": ("rotation.cpp", "2181\n4122\n3183\n"),
    "selection": ("selection.cpp", "-1\n43\n32\n"),
    "orders": ("orders.cpp", "109\n210\n407\n"),
    "choices": ("choices.cpp", "13\n134\n216\n"),
    "proposals": ("proposals.cpp", "117\n336\n124\n"),
}
CASES = {
    "check": ("check.cpp", "-222\n-217\n-212\n"),
    **SCRIPT_CASES,
    "lineup": (("lineup/arbiter.cpp", "lineup/policy.cpp"), "31\n32\n11\n"),
    "team": (("team/arbiter.cpp", "team/policy.cpp", "team/board.cpp"), "10802\n10904\n21106\n"),
    "callbacks": (("callbacks/team.cpp", "callbacks/left.cpp", "callbacks/right.cpp"), "100812\n141016\n181220\n"),
    "references": (("references/team.cpp", "references/left.cpp", "references/right.cpp"), "3215\n5218\n7221\n"),
    "rescue": (("rescue/team.cpp", "rescue/triage.cpp", "rescue/rotation.cpp"), "140\n0\n314\n"),
    "salvo": (("salvo/team.cpp", "salvo/choose.cpp", "salvo/replay.cpp"), "107\n308\n0\n"),
}
Invoke = Callable[..., str]


def run(*command, timeout=90, **kwargs) -> str:
    result = subprocess.run(command, text=True, errors="replace", capture_output=True,
                            timeout=timeout, **kwargs)
    if result.returncode:
        # A tablet batch can print thousands of successful cases before a
        # failure. The failing file and optimization level are on stderr.
        stdout = result.stdout
        if len(stdout) > 4096:
            stdout = "... (earlier output omitted)\n" + stdout[-4096:]
        raise RuntimeError(f"{shlex.join(map(str, command))} exited {result.returncode}\n"
                           f"{stdout}{result.stderr}")
    return result.stdout


def binaries(build: Path, names: list[str], suffix: str = "") -> dict[str, Path]:
    build = build.resolve()
    if (build / "compiler").is_dir():
        build /= "compiler"
    paths = {name: build / (name + suffix) for name in names}
    for path in paths.values():
        if not path.is_file():
            raise RuntimeError(f"Missing binary: {path}. Build compiler targets first.")
    return paths


def linux(build: Path, names: list[str], tmp: Path) -> Invoke:
    paths = binaries(build, names)

    def invoke(name, *args):
        return run(paths[name], *args, cwd=tmp)

    return invoke


def windows(build: Path, names: list[str], tmp: Path, tools: Path | None) -> Invoke:
    paths = binaries(build, names, ".exe")
    env = os.environ.copy()
    env.setdefault("WINEDEBUG", "-all")
    if tools:
        # Optional locally extracted Debian/Ubuntu Wine packages and prepared prefix.
        tools = tools.resolve()
        lib = tools / "root/usr/lib"
        wine = lib / "wine/wine64"
        env.update(LD_LIBRARY_PATH=str(lib / "x86_64-linux-gnu"),
                   WINESERVER=str(lib / "wine/wineserver64"), WINELOADER=str(wine),
                   WINEDLLPATH=str(lib / "x86_64-linux-gnu/wine"), WINEPREFIX=str(tools / "wine"))
    else:
        wine = os.getenv("WINE") or shutil.which("wine64") or "wine"

    def invoke(name, *args):
        return run(wine, paths[name], *args, env=env, cwd=tmp)

    return invoke


@contextmanager
def android(build: Path, names: list[str], tmp: Path, fixtures: list[Path]):
    paths = binaries(build, names)
    sdk = os.getenv("ANDROID_SDK_ROOT") or os.getenv("ANDROID_HOME") or Path.home() / "Android/Sdk"
    adb = os.getenv("ADB") or shutil.which("adb") or Path(sdk) / "platform-tools/adb"
    # Resolve ANDROID_SERIAL once, so a later device change cannot redirect cleanup.
    serial = run(adb, "get-serialno").strip()
    if not serial or serial == "unknown":
        raise RuntimeError("No Android device selected. Set ANDROID_SERIAL or use --skip-android.")

    def device(*args, **kwargs):
        return run(adb, "-s", serial, *args, **kwargs)

    abi = device("shell", "-T", "getprop ro.product.cpu.abi").strip()
    if abi != "arm64-v8a":
        raise RuntimeError(f"Expected Android arm64-v8a, got {abi!r}")
    remote = device("shell", "-T", "mktemp -d /data/local/tmp/advcc.XXXXXXXX").strip()
    if not re.fullmatch(r"/data/local/tmp/advcc\.[a-zA-Z0-9]{8}", remote):
        raise RuntimeError(f"Unexpected Android temporary path: {remote!r}")
    try:
        device("push", "-Z", *paths.values(), *fixtures, remote + "/", timeout=600)
        device("shell", "-T", f"cd {remote} && chmod 700 {shlex.join(names)}")

        def invoke(name, *args, timeout=90):
            command = shlex.join([name if name.startswith("/") else "./" + name, *args])
            return device("shell", "-T", f"cd {remote} && exec {command}", timeout=timeout)

        def pull(name):
            device("pull", f"{remote}/{name}", tmp / name)

        yield invoke, pull
    finally:
        device("shell", "-T", "rm", "-rf", remote)


def command(name: str) -> tuple[str, ...]:
    if name in ("host", "bench"):
        return f"advcc_{name}", "--check"
    return (f"advcc_{name}_test",)


def check(label: str, invoke: Invoke, host: Invoke | None, tmp: Path, options, pull=None) -> None:
    failures = []

    def attempt(name, test, *args):
        try:
            test(*args)
        except (OSError, subprocess.TimeoutExpired, RuntimeError) as error:
            if not options.keep_going:
                raise
            failures.append(name)
            print(f"{label}: {name} failed: {error}", file=sys.stderr, flush=True)
        else:
            return True
        return False

    for name in options.tests:
        if attempt(name, invoke, *command(name)):
            print(f"{label}: {name} passed", flush=True)
    if not options.skip_cli:
        # Within the CLI suite later checks depend on earlier outputs. Do
        # not compare stale or partial files if a compiler invocation fails.
        attempt("cli", check_cli, label, invoke, host, tmp, pull)
    if failures:
        raise RuntimeError(f"{label} failed {len(failures)} suites: " + ", ".join(failures))


def check_cli(label: str, invoke: Invoke, host: Invoke | None, tmp: Path, pull) -> None:
    def execute(runner, stem, *args):
        expected = CASES[stem][1]
        inputs = () if stem in ("rescue", "salvo") else ("--arg", "5")
        output = runner("advcc", "--run", *inputs, "--repeat", "3", *args)
        if output != expected:
            raise RuntimeError(f"{label} {args}: expected {expected!r}, got {output!r}")

    # Compile and archive locally on each target, then swap the two
    # intermediate formats with the host in both directions.
    objects = [f"{label}-arbiter.o", "policy.o"]
    for src, obj in zip(CASES["lineup"][0], objects):
        invoke("advcc", "-c", src, "-o", obj)
    archive = f"lib{label}.a"
    invoke("advar", "rcs", archive, objects[1])
    if host is None:
        execute(invoke, "lineup", objects[0], archive)
        print(f"{label}: local ADVO/ADVA round trip passed", flush=True)
    else:
        for local, reference in [(objects[0], "linux-arbiter.o"), (archive, "liblinux.a")]:
            if pull:
                pull(local)
            if (tmp / local).read_bytes() != (tmp / reference).read_bytes():
                raise RuntimeError(f"{label} {local} differs from {reference}")
        execute(invoke, "lineup", "linux-arbiter.o", "-L.", "-llinux")
        execute(host, "lineup", objects[0], archive)
        print(f"{label}: ADVO/ADVA exchange passed", flush=True)

    for stem, (source, _) in CASES.items():
        for level in LEVELS:
            reference = f"linux-{stem}-{level}.advm"
            image = f"{label}-{stem}-{level}.advm"
            execute(invoke, stem, "-nostdinc++", "-Istdlib", f"-O{level}", "-o", image,
                    *((source,) if isinstance(source, str) else source),
                    *(("-L.", "-lnew") if stem == "vectors" else ()))
            if host is None:
                execute(invoke, stem, image)
                print(f"{label}: {stem} -O{level} compiled and reloaded", flush=True)
                continue
            if pull:
                pull(image)
            execute(invoke, stem, reference)
            if label != "linux":
                execute(host, stem, image)
            expected, actual = (tmp / reference).read_bytes(), (tmp / image).read_bytes()
            if actual != expected:
                first = next((i for i, (a, b) in enumerate(zip(expected, actual)) if a != b),
                             min(len(expected), len(actual)))
                raise RuntimeError(f"{label} {stem} -O{level}: ADVM differs at byte {first} "
                                   f"(Linux {len(expected)} bytes, target {len(actual)} bytes)")
            print(f"{label}: {stem} -O{level} passed, ADVM SHA256 {hashlib.sha256(actual).hexdigest()}",
                  flush=True)


def corpus_module():
    # The device runner can also be used without a C++ corpus checkout.
    sys.path.insert(0, str(ROOT / "compiler/tests"))
    try:
        import differential
        return differential
    finally:
        sys.path.pop(0)


def prepare_corpus(build: Path, tmp: Path, suites: list[str], batch: bool):
    """Pack fixtures and the exact standard library used on the tablet."""
    diff = corpus_module()

    suites = diff.SUITES if suites == ["all"] else list(dict.fromkeys(suites))
    missing = set(suites) - set(diff.SUITES)
    if missing:
        raise RuntimeError(f"Unknown corpus suites: {sorted(missing)}")
    cases = list(diff.fixtures(suites, tmp, 0, 0))
    if not cases:
        raise RuntimeError("No fixed fixtures selected")
    bundle = tmp / "cases.tar"
    binary = "advcc_corpus" if batch else "advcc"
    with tarfile.open(bundle, "w") as archive:
        archive.add(diff.LIBRARY, "stdlib")
        for suite in suites:
            archive.add(diff.CORPUS / suite, "corpus/" + suite)
        if any(suite in diff.NEW_SUITES for suite in suites):
            archive.add(binaries(build, [binary])[binary].parent / "lib/libnew.a", "libnew.a")
        if batch:
            listing = tmp / "cases.txt"
            with listing.open("w", encoding="utf-8") as out:
                for case in cases:
                    stack, libs = diff.vm_flags(case)
                    print(stack[-1] if stack else 0, int(bool(libs)), "corpus/" + case.name, file=out)
            archive.add(listing, "cases.txt")

    # Pass quoted literal paths to sh. Group each case's levels so the failing
    # source and optimization level survive a nonzero compiler exit.
    script = tmp / "corpus.sh"
    with script.open("w", encoding="utf-8") as out:
        print("set -eu", "tar -xf cases.tar", sep="\n", file=out)
        if batch:
            print(f"exec timeout {max(90, len(cases))} ./advcc_corpus cases.txt", file=out)
            return binary, [bundle, script], cases
        for case in cases:
            stack, libs = diff.vm_flags(case)
            args = shlex.join([*stack, "corpus/" + case.name, *libs])
            print("for level in 0 1 2; do", file=out)
            print('  timeout 30 ./advcc -nostdinc++ -Istdlib -L. --run -O"$level" ' + args +
                  ' || { echo ' + shlex.quote("failed " + case.name) + ' -O"$level" >&2; exit 1; }',
                  file=out)
            print("done", file=out)
    return binary, [bundle, script], cases


def describe_inputs(bundle: Path, checked: dict, batch: bool) -> str:
    """Digest the actual payload, ignoring archive paths' metadata and order."""
    support = {}
    with tarfile.open(bundle) as archive:
        for member in archive:
            if not member.isfile():
                continue
            with archive.extractfile(member) as stream:
                data = stream.read()
            if member.name == "cases.txt":
                for line in data.decode("utf-8").splitlines():
                    stack, library, path = line.split(maxsplit=2)
                    case = checked[path.removeprefix("corpus/")]
                    case["stack_words"], case["new"] = int(stack), bool(int(library))
                continue
            digest = hashlib.sha256(data).hexdigest()
            name = member.name.removeprefix("corpus/")
            if member.name.startswith("corpus/") and name in checked:
                checked[name]["source"] = digest
            else:
                support[member.name] = digest
    for name, case in checked.items():
        if "source" not in case or (batch and "stack_words" not in case):
            raise RuntimeError(f"incomplete device bundle for {name}")
    return hashlib.sha256(json.dumps(support, sort_keys=True).encode()).hexdigest()


def check_corpus(bundle: Path, cases, results: list[str], batch: bool, output: Path | None) -> None:
    assertion_suites = corpus_module().ASSERTION_SUITES
    if len(results) != len(cases) * 3:
        raise RuntimeError(f"Expected {len(cases) * 3} results, got {len(results)}")
    checked = {}
    for i, case in enumerate(cases):
        rows = [line.split() for line in results[i * 3:i * 3 + 3]]
        if any(len(row) != (5 if batch else 1) for row in rows):
            raise RuntimeError(f"{case.name}: unexpected output: {rows!r}")
        values = [row[0] for row in rows]
        if len(set(values)) != 1 or not re.fullmatch(r"-?[0-9]+", values[0]):
            raise RuntimeError(f"{case.name}: -O0/-O1/-O2 mismatch: {values!r}")
        if case.path.parent.name in assertion_suites and int(values[0]):
            raise RuntimeError(f"{case.name}: failed upstream assertion at {values[0]}")
        checked[case.name] = {"value": int(values[0])}
        if batch:
            fields = ["instructions", "max_slots", "init_cost", "decision_cost"]
            if not all(re.fullmatch("[0-9]+", field) for row in rows for field in row[1:]):
                raise RuntimeError(f"{case.name}: invalid cost data: {rows!r}")
            checked[case.name]["levels"] = [dict(zip(fields, map(int, row[1:]))) for row in rows]
    if output:
        # Hash the exact bytes sent to the tablet. A fixture may have been
        # edited locally during a long run. Publish only completed batches.
        support = describe_inputs(bundle, checked, batch)
        data = {"schema": 1, "support": support, "cases": checked}
        output.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=output.parent) as directory:
            path = Path(directory) / "results.json"
            path.write_text(json.dumps(data, sort_keys=True), encoding="utf-8")
            path.replace(output)
    print(f"android: {len(cases)} corpus cases agree at -O0/-O1/-O2 (no native oracle)")


def device_corpus(build: Path, tmp: Path, suites: list[str], output: Path | None, batch: bool) -> None:
    """Batch trusted fixtures on the tablet without a native compiler or Python there."""
    binary, payload, cases = prepare_corpus(build, tmp, suites, batch)
    with android(build, [binary], tmp, payload) as (invoke, _):
        results = invoke("/system/bin/sh", "corpus.sh", timeout=max(120, len(cases)) + 30).splitlines()
    check_corpus(payload[0], cases, results, batch, output)


def device_codegen(build: Path, tmp: Path) -> None:
    """Reuse the host's codegen checks in a single shell session on the device."""
    cases = runpy.run_path(str(ROOT / "compiler/tests/codegen.py"))["probes"]()
    folder = tmp / "probes"
    folder.mkdir()
    script = tmp / "codegen.sh"
    with script.open("w", encoding="utf-8") as out:
        print("set -eu", file=out)
        for index, case in enumerate(cases):
            source = folder / f"{index}.cpp"
            source.write_text(case.program, encoding="utf-8")
            for flags in case.commands():
                cmd = ["./advcc", "-nostdinc++", "-Istdlib", "-O2", f"probes/{source.name}", *flags]
                # Keep the disassembly, program result and stats separate. None
                # of these trusted, numeric probes prints a record separator.
                print(f"{shlex.join(cmd)} 2>stats || {{ cat probes/{source.name} stats >&2; exit 1; }}", file=out)
                print(r"printf '\036'; cat stats; printf '\036'", file=out)
    with android(build, ["advcc"], tmp, [script, folder, ROOT / "compiler/stdlib"]) as (invoke, _):
        fields = invoke("/system/bin/sh", "codegen.sh", timeout=180).split("\x1e")
    if len(fields) != 2 * sum(1 + len(c.runs) for c in cases) + 1 or fields[-1]:
        raise RuntimeError("unexpected codegen response length")
    values = iter(fields)
    for case in cases:
        case.verify([(next(values), next(values)) for _ in case.commands()])
    print(f"android: {len(cases)} code quality checks passed")


def device_typescript(build: Path, tmp: Path) -> None:
    """Check saved TS objects with both collector implementations on ARM64."""
    directory = ROOT / "compiler/examples/ts"
    tests = ROOT / "compiler/tests/ts"
    upstream = tests / "corpus"
    # Share the Node oracle, arguments, budgets and per-level stack limits.
    cases = runpy.run_path(str(tests / "cases.py"))["CASES"]
    external = sum(upstream in c.path.parents for c in cases)
    if not any(c.path.parent == upstream / "test262" for c in cases):
        raise RuntimeError("missing Test262 suites")
    lib = binaries(build, ["advtsc"])["advtsc"].parent / "lib"
    script = tmp / "typescript.sh"
    labels = []
    with script.open("w", encoding="utf-8") as out:
        print("set -eu", file=out)
        def expect(tag, command, expected):
            print("echo " + shlex.quote(tag), command, sep="\n", file=out)
            labels.append((tag, expected))

        def reject(command, reason):
            print(f"if {command} >log 2>&1; then exit 1; fi", file=out)
            print(f"grep -Fq {shlex.quote(reason)} log || {{ cat log >&2; exit 1; }}", file=out)

        for index, case in enumerate(cases):
            # Push each tree intact so relative imports and colliding
            # names in independent upstream suites work as on the host.
            base = tests if tests in case.path.parents else directory.parent
            src = case.path.relative_to(base).as_posix()
            name = src.removesuffix(".ts")
            obj = "ts-combat.o" if name == "ts/combat" else f"case-{index}.o"
            flags = [item for arg in case.args for item in ("--arg", arg)]
            if case.words is not None:
                flags.extend(("--words", str(case.words)))
            if case.budget is not None:
                flags.extend(("--budget", str(case.budget)))
            print(f"./advtsc -c {shlex.quote(src)} -o {obj}", file=out)
            for level, size in enumerate(case.stack):
                stack = f"--stack-words {size}" if size else ""
                for width in (16, 32):
                    tag = f"{name} -O{level} gc{width}"
                    print(f"./advtsc -O{level} {obj} -L. -lgc{width} {stack} -o output.advm", file=out)
                    expect(tag, f"./advtsc --run output.advm --repeat {len(case.results)} {shlex.join(flags)}",
                           case.results)
                    if name == "roots":
                        reject("./advtsc --run output.advm --words 4096 --budget 10000 --init-budget 100000",
                               "budget exhausted")
        # Exercise the internal runtime ABI, including a 512-node cycle,
        # fragmented free blocks and objects beyond the compact address range.
        print("./advtsc -c high.ts -o high.o", file=out)
        for level in range(3):
            expect(f"high -O{level}", f"./advtsc -O{level} high.o -L. -lgc32 --run --words 70000 "
                   "--init-budget 5000000", [42])
            for width in (16, 32):
                for entry, words in (("decide", 1024), ("chain", 4096), ("fragments", 1024)):
                    expect(f"{entry} -O{level} gc{width}",
                           f"./advcc -O{level} --run --words {words} --budget 3000000 --entry {entry} "
                           f"--repeat 2 -L. gc.cpp -lgc{width}", [42, 42])
        # Run the same managed object at the two critical layout boundaries.
        for width, words in ((16, 65536), (32, 70000)):
            expect(f"gc{width} {words} cells", f"./advtsc --run ts-combat.o -L. -lgc{width} --words {words}",
                   [141])
        reject("./advtsc --run ts-combat.o -L. -lgc16 --words 65537", "code 16")
    files = [directory, upstream, script, lib / "libgc16.a", lib / "libgc32.a",
             *sorted(tests.glob("*.ts")), tests / "gc.cpp"]
    with android(build, ["advtsc", "advcc"], tmp, files) as (invoke, _):
        lines = invoke("/system/bin/sh", "typescript.sh", timeout=180).splitlines()
    for tag, expected in labels:
        actual, lines = lines[:1 + len(expected)], lines[1 + len(expected):]
        if actual != [tag, *map(str, expected)]:
            raise RuntimeError(f"{tag}: got {actual!r}, expected {expected}")
    if lines:
        raise RuntimeError(f"unexpected advtsc output: {lines!r}")
    print(f"android: {len(cases)} TS cases including {external} upstream suites "
          "at -O0/-O1/-O2 with gc16 and gc32, "
          "GC stress, budget and layout limits passed")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host-dir", type=Path, default=ROOT / "build/advcc")
    parser.add_argument("--peer-dir", type=Path, help="also test a second Linux build against the host")
    parser.add_argument("--win-dir", type=Path, default=ROOT / "build/win")
    parser.add_argument("--android-dir", type=Path, default=ROOT / "build/android/arm64-v8a")
    parser.add_argument("--wine-tools", type=Path, help="directory containing root/usr/lib and wine/")
    parser.add_argument("--skip-windows", action="store_true")
    parser.add_argument("--android-only", action="store_true",
                        help="run Android checks locally on the device, no host build or Wine")
    parser.add_argument("--device-suites", nargs="+", metavar="SUITE",
                        help="with --android-only, also compare corpus optimization levels (or all)")
    parser.add_argument("--device-output", type=Path,
                        help="save verified tablet outputs for differential.py --device-results")
    parser.add_argument("--device-batch", action="store_true",
                        help="use advcc_corpus to link all levels in one device process and collect costs")
    parser.add_argument("--device-codegen", action="store_true",
                        help="check generated opcodes, results and instruction costs on Android")
    parser.add_argument("--device-ts", action="store_true",
                        help="also run managed TS examples and both GC layouts on Android")
    parser.add_argument("--skip-android", action="store_true")
    parser.add_argument("--skip-cli", action="store_true")
    parser.add_argument("--keep-going", action="store_true",
                        help="run all independent units and CLI on the current target before failing")
    parser.add_argument("--tests", nargs="*", choices=TESTS, default=TESTS,
                        help="unit tests to run (empty for CLI only)")
    options = parser.parse_args()
    if options.android_only and (options.skip_android or options.peer_dir):
        parser.error("--android-only cannot be combined with --skip-android or --peer-dir")
    if options.device_suites and not options.android_only:
        parser.error("--device-suites requires --android-only")
    if (options.device_output or options.device_batch) and not options.device_suites:
        parser.error("--device-output and --device-batch require --device-suites")
    if options.device_ts and not options.android_only:
        parser.error("--device-ts requires --android-only")
    if options.device_codegen and not options.android_only:
        parser.error("--device-codegen requires --android-only")
    if options.skip_cli and not any((options.tests, options.device_suites, options.device_ts,
                                     options.device_codegen)):
        parser.error("no checks selected")

    names = [command(name)[0] for name in options.tests]
    if not options.skip_cli:
        names.extend(("advcc", "advar"))
    with tempfile.TemporaryDirectory(prefix="advcc-targets-") as directory:
        tmp = Path(directory)
        if options.device_codegen:
            device_codegen(options.android_dir, tmp)
        if options.device_ts:
            device_typescript(options.android_dir, tmp)
        if options.device_suites:
            device_corpus(options.android_dir, tmp, options.device_suites, options.device_output,
                          options.device_batch)
        if not names:
            return
        host = None if options.android_only else linux(options.host_dir, names, tmp)
        fixtures = []
        if not options.skip_cli:
            (tmp / "check.cpp").write_text(SOURCE, encoding="ascii")
            (tmp / "weights.hpp").write_text("#pragma once\n#define COUNT 3\n", encoding="ascii")
            shutil.copytree(ROOT / "compiler/stdlib", tmp / "stdlib")
            fixtures = [tmp / "check.cpp", tmp / "weights.hpp", tmp / "stdlib"]
            lib_build = options.android_dir if options.android_only else options.host_dir
            shutil.copyfile(binaries(lib_build, ["advcc"])["advcc"].parent / "lib/libnew.a",
                            tmp / "libnew.a")
            fixtures.append(tmp / "libnew.a")
            for name, _ in SCRIPT_CASES.values():
                shutil.copyfile(ROOT / "compiler/tests/targets" / name, tmp / name)
                fixtures.append(tmp / name)
            for example in ("lineup", "team", "rescue", "salvo"):
                shutil.copytree(ROOT / "compiler/examples" / example, tmp / example)
                fixtures.append(tmp / example)
            for fixture in ("callbacks", "references"):
                shutil.copytree(ROOT / "compiler/tests/targets" / fixture, tmp / fixture)
                fixtures.append(tmp / fixture)
            if not options.android_only:
                fixtures.extend([tmp / "linux-arbiter.o", tmp / "liblinux.a"])
                fixtures.extend(tmp / f"linux-{stem}-{i}.advm" for stem in CASES for i in LEVELS)
        if options.android_only:
            with android(options.android_dir, names, tmp, fixtures) as (invoke, _):
                check("android", invoke, None, tmp, options)
            return
        check("linux", host, host, tmp, options)
        if options.peer_dir:
            check("peer", linux(options.peer_dir, names, tmp), host, tmp, options)
        if not options.skip_windows:
            wine = windows(options.win_dir, names, tmp, options.wine_tools)
            check("windows", wine, host, tmp, options)
        if not options.skip_android:
            with android(options.android_dir, names, tmp, fixtures) as (invoke, pull):
                check("android", invoke, host, tmp, options, pull)


if __name__ == "__main__":
    try:
        main()
    except (OSError, subprocess.TimeoutExpired, RuntimeError) as error:
        sys.exit(f"advcc targets failed: {error}")
