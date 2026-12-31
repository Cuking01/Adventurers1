#!/usr/bin/env python3
"""Run prebuilt advcc and advtsc tests on Linux, Wine and Android."""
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
from typing import Callable, NamedTuple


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


def run(*command, timeout=90, stats=False, file_capture=False, **kwargs) -> str:
    if file_capture:
        # A persistent Wine server can leave services.exe holding the first
        # program's stderr open. Wait for the program, not EOF on its pipes.
        with (tempfile.TemporaryFile("w+", errors="replace") as out,
              tempfile.TemporaryFile("w+", errors="replace") as err):
            result = subprocess.run(command, stdout=out, stderr=err, timeout=timeout, **kwargs)
            out.seek(0)
            err.seek(0)
            result.stdout, result.stderr = out.read(), err.read()
    else:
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
    return result.stdout + result.stderr if stats else result.stdout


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

    def invoke(name, *args, stats=False, timeout=90):
        return run(paths[name], *args, cwd=tmp, stats=stats, timeout=timeout)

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

    def invoke(name, *args, stats=False, timeout=90):
        return run(wine, paths[name], *args, env=env, cwd=tmp, stats=stats, timeout=timeout,
                   file_capture=True)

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

        def invoke(name, *args, timeout=90, stats=False):
            command = shlex.join([name if name.startswith("/") else "./" + name, *args])
            return device("shell", "-T", f"cd {remote} && exec {command}", timeout=timeout, stats=stats)

        def pull(name):
            device("pull", f"{remote}/{name}", tmp / name)

        yield invoke, pull
    finally:
        device("shell", "-T", "rm", "-rf", remote)


def command(name: str) -> tuple[str, ...]:
    if name == "ts_system":
        return "advcc_ts_system_test", "libgc16.a", "libgc32.a"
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


def execution_metrics(tag: str, lines: list[str], expected: list[str]) -> dict:
    """Validate one reloaded image. Preserve each call's fee, including initialization."""
    n = len(expected)
    if lines[:n] != expected or len(lines) != 2 * n + 2:
        raise RuntimeError(f"{tag}: expected {expected} and statistics, got {lines!r}")
    size = re.fullmatch(r"instructions ([0-9]+), functions ([0-9]+), globals ([0-9]+)", lines[n])
    if not size:
        raise RuntimeError(f"{tag}: bad image statistics: {lines[n]!r}")
    costs = []
    for index, line in enumerate(lines[n + 1:]):
        stage = "initialization" if index == 0 else "decision"
        fee = re.fullmatch(stage + r" cost ([0-9]+)/([0-9]+)", line)
        if not fee or int(fee[1]) > int(fee[2]):
            raise RuntimeError(f"{tag}: bad {stage} cost: {line!r}")
        costs.append(int(fee[1]))
    return {"instructions": int(size[1]), "functions": int(size[2]), "globals": int(size[3]),
            "results": lines[:n], "initialization": costs[0], "decisions": costs[1:]}


def check_cli(label: str, invoke: Invoke, host: Invoke | None, tmp: Path, pull) -> None:
    def execute(runner, stem, *args, stats=False):
        expected = CASES[stem][1]
        inputs = () if stem in ("rescue", "salvo") else ("--arg", "5")
        if stats:
            output = runner("advcc", "--run", *inputs, "--repeat", "3", "--stats", *args, stats=True)
            return execution_metrics(f"{label} {args}", output.splitlines(), expected.splitlines())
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
                execute(invoke, stem, image, stats=True)
                print(f"{label}: {stem} -O{level} compiled and reloaded", flush=True)
                continue
            if pull:
                pull(image)
            measured = execute(invoke, stem, reference, stats=True)
            if label != "linux":
                baseline = execute(host, stem, image, stats=True)
                if baseline != measured:
                    raise RuntimeError(f"{label} {stem} -O{level}: execution differs: "
                                       f"Linux {baseline}, target {measured}")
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


def prepare_corpus(build: Path, tmp: Path, suites: list[str], batch: bool, artifacts=False,
                   *, generated=0, seed=None, keep_going=False):
    """Pack fixtures and the exact standard library used on the tablet."""
    diff = corpus_module()

    suites = diff.SUITES if suites == ["all"] else list(dict.fromkeys(suites))
    missing = set(suites) - set(diff.SUITES)
    if missing:
        raise RuntimeError(f"Unknown corpus suites: {sorted(missing)}")
    cases = list(diff.fixtures(suites, tmp, diff.DEFAULT_SEED if seed is None else seed, generated))
    if not cases:
        raise RuntimeError("No fixed fixtures selected")
    bundle = tmp / "cases.tar"
    binary = "advcc_corpus" if batch else "advcc"
    with tarfile.open(bundle, "w") as archive:
        archive.add(diff.LIBRARY, "stdlib")
        for suite in suites:
            archive.add(diff.CORPUS / suite, "corpus/" + suite)
        # The generator writes into our private directory. Keep the exact
        # same names for the desktop inputs, device inputs and source hashes.
        for case in cases:
            if case.path.parent == tmp:
                archive.add(case.path, "corpus/" + case.name)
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
            command = f"timeout {max(90, len(cases))} ./advcc_corpus cases.txt"
            if keep_going:
                command += " --keep-going"
            if artifacts:
                print(command + " --artifacts images", "cd images", "find . -type f | xargs sha256sum",
                      sep="\n", file=out)
            else:
                print("exec " + command, file=out)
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


def write_report(output: Path, data: dict, *, indent=None) -> None:
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as directory:
        path = Path(directory) / "results.json"
        path.write_text(json.dumps(data, sort_keys=True, indent=indent) + "\n", encoding="utf-8")
        path.replace(output)


def save_corpus(output: Path, bundle: Path, checked: dict, batch: bool, targets=("Android",)) -> None:
    # Hash the exact payload. Fixtures may have changed during a long batch.
    support = describe_inputs(bundle, checked, batch)
    write_report(output, {"schema": 1, "targets": targets, "support": support, "cases": checked})


def check_corpus(bundle: Path, cases, results: list[str], batch: bool, output: Path | None,
                 label="android") -> dict:
    assertion_suites = corpus_module().ASSERTION_SUITES
    if len(results) != len(cases) * 3:
        raise RuntimeError(f"Expected {len(cases) * 3} results, got {len(results)}")
    checked = {}
    evaluated = 0
    for i, case in enumerate(cases):
        rows = [line.split() for line in results[i * 3:i * 3 + 3]]
        if any(len(row) != (5 if batch else 1) for row in rows):
            raise RuntimeError(f"{case.name}: unexpected output: {rows!r}")
        values = [row[0] for row in rows]
        if len(set(values)) != 1 or not re.fullmatch(r"-?[0-9]+", values[0]):
            raise RuntimeError(f"{case.name}: -O0/-O1/-O2 mismatch: {values!r}")
        if case.path.parent.name in assertion_suites and int(values[0]):
            raise RuntimeError(f"{case.name}: failed upstream assertion at {values[0]}")
        if case.expected is not None:
            if int(values[0]) != case.expected:
                raise RuntimeError(f"{case.name}: expected {case.expected} from Python, got {values[0]}")
            evaluated += 1
        checked[case.name] = {"value": int(values[0])}
        if batch:
            fields = ["instructions", "max_slots", "init_cost", "decision_cost"]
            if not all(re.fullmatch("[0-9]+", field) for row in rows for field in row[1:]):
                raise RuntimeError(f"{case.name}: invalid cost data: {rows!r}")
            checked[case.name]["levels"] = [dict(zip(fields, map(int, row[1:]))) for row in rows]
    if output:
        save_corpus(output, bundle, checked, batch)
    print(f"{label}: {len(cases)} corpus cases agree at -O0/-O1/-O2 (no native oracle)", flush=True)
    if evaluated:
        print(f"{label}: {evaluated} generated results also match Python", flush=True)
    return checked


def device_corpus(build: Path, tmp: Path, suites: list[str], output: Path | None, batch: bool,
                  *, generated=0, seed=None, keep_going=False) -> None:
    """Batch trusted fixtures on the tablet without a native compiler or Python there."""
    binary, payload, cases = prepare_corpus(build, tmp, suites, batch, generated=generated, seed=seed,
                                            keep_going=keep_going)
    with android(build, [binary], tmp, payload) as (invoke, _):
        results = invoke("/system/bin/sh", "corpus.sh", timeout=max(120, len(cases)) + 30).splitlines()
    check_corpus(payload[0], cases, results, batch, output)


def attach_artifacts(checked: dict, digests) -> None:
    """Join a potentially unordered directory listing to the fixed input order."""
    files = {}
    for filename, digest in digests:
        if filename in files or not re.fullmatch("[0-9a-f]{64}", digest):
            raise RuntimeError(f"invalid or duplicate artifact digest for {filename}")
        files[filename] = digest
    for index, (name, record) in enumerate(checked.items()):
        try:
            record["advo"] = files.pop(f"{index}.o")
            for level, row in enumerate(record["levels"]):
                row["advm"] = files.pop(f"{index}.{level}.advm")
        except KeyError as error:
            raise RuntimeError(f"{name}: missing artifact {error}") from error
    if files:
        raise RuntimeError(f"unexpected corpus artifact {next(iter(files))}")


def android_digests(lines: list[str]):
    for line in lines:
        fields = line.split()
        if len(fields) != 2:
            raise RuntimeError(f"bad sha256sum output: {line!r}")
        yield fields[1].removeprefix("./"), fields[0]


def compare_artifacts(label: str, reference: dict, current: dict) -> None:
    if current.keys() != reference.keys():
        raise RuntimeError(f"{label}: different C++ corpus case list")
    errors = []
    for name, left in reference.items():
        right = current[name]
        fields = [key for key in ("advo", "value") if left[key] != right[key]]
        for level in LEVELS:
            a, b = left["levels"][level], right["levels"][level]
            fields += [f"-O{level} {key}" for key in a if a[key] != b[key]]
        if fields:
            errors.append(f"{name}: {', '.join(fields)}")
    if errors:
        raise RuntimeError(f"{label}: {len(errors)} C++ cases differ from Linux\n" + "\n".join(errors[:20]))
    print(f"{label}: {len(reference)} C++ objects and {3 * len(reference)} images, results and costs "
          "match Linux", flush=True)


def cross_corpus(options, tmp: Path) -> None:
    """Compile one input bundle everywhere. Only transfer hashes back from the tablet."""
    tmp.mkdir()
    build = options.android_dir if options.android_only else options.host_dir
    binary, payload, cases = prepare_corpus(build, tmp, options.compare_corpus, True, artifacts=True,
                                           generated=options.generated, seed=options.seed,
                                           keep_going=options.keep_going)
    timeout = max(180, len(cases) + 90)
    verified = []

    def desktop(label, invoke):
        flags = ("--keep-going",) if options.keep_going else ()
        rows = invoke(binary, "cases.txt", "--artifacts", label, *flags, timeout=timeout).splitlines()
        checked = check_corpus(payload[0], cases, rows, True, None, label)
        folder = tmp / label
        attach_artifacts(checked, ((f.name, hashlib.sha256(f.read_bytes()).hexdigest())
                                   for f in folder.iterdir()))
        verified.append({"linux": "Linux", "peer": "peer", "windows": "Wine"}[label])
        return checked

    def tablet():
        with android(options.android_dir, [binary], tmp, payload) as (invoke, _):
            lines = invoke("/system/bin/sh", "corpus.sh", timeout=timeout).splitlines()
        count = 3 * len(cases)
        checked = check_corpus(payload[0], cases, lines[:count], True, None)
        attach_artifacts(checked, android_digests(lines[count:]))
        verified.append("Android")
        return checked

    if options.android_only:
        reference = tablet()
    else:
        # Expand our own trusted bundle in this private directory. It also
        # contains the one archive used by all targets, including Android.
        with tarfile.open(payload[0]) as archive:
            for member in archive:
                if member.isfile():
                    archive.extract(member, tmp)
        reference = desktop("linux", linux(options.host_dir, [binary], tmp))
        if options.peer_dir:
            peer = linux(options.peer_dir, [binary], tmp)
            compare_artifacts("peer", reference, desktop("peer", peer))
        if not options.skip_windows:
            wine = windows(options.win_dir, [binary], tmp, options.wine_tools)
            compare_artifacts("windows", reference, desktop("windows", wine))
        if not options.skip_android:
            compare_artifacts("android", reference, tablet())
    if options.device_output:
        save_corpus(options.device_output, payload[0], reference, True, verified)


def check_rejections(cases, fields: list[str]) -> None:
    if len(fields) != 2 * len(cases) + 1 or fields[-1]:
        raise RuntimeError("unexpected diagnostic response length")
    failures = []
    for (source, case, message), status, diagnostic in zip(cases, fields[::2], fields[1::2]):
        if status != "1" or message not in diagnostic:
            failures.append(f"{source.parent.name}/{source.name} REJECT_CASE={case}: "
                            f"expected exit 1 and {message!r}, got exit {status} and {diagnostic.strip()!r}")
    if failures:
        raise RuntimeError(f"android: {len(failures)} unexpected diagnostics\n" + "\n".join(failures))


def device_diagnostics(build: Path, tmp: Path) -> None:
    module = runpy.run_path(str(ROOT / "compiler/tests/cpp_diagnostics.py"))
    cases = list(module["rejection_cases"]())
    folder = tmp / "negative"
    folder.mkdir()
    script = tmp / "diagnostics.sh"
    with script.open("w", encoding="utf-8") as out:
        print("set -eu", file=out)
        for source, case, _ in cases:
            # The same basename can appear in several corpus suites.
            dest = folder / source.parent.name / source.name
            if not dest.exists():
                dest.parent.mkdir(exist_ok=True)
                shutil.copyfile(source, dest)
            cmd = ["./advcc", "-nostdinc++", "-Istdlib", "--check", f"-DREJECT_CASE={case}",
                   dest.relative_to(tmp).as_posix()]
            print(f"rc=0; {shlex.join(cmd)} >out 2>err || rc=$?", file=out)
            print(r"""printf '%s\036' "$rc"; cat err; printf '\036'""", file=out)
    with android(build, ["advcc"], tmp, [script, folder, ROOT / "compiler/stdlib"]) as (invoke, _):
        fields = invoke("/system/bin/sh", script.name, timeout=300).split("\x1e")
    check_rejections(cases, fields)
    print(f"android: {len(cases)} C++ rejection diagnostics passed")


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


class ManagedCheck(NamedTuple):
    source: str
    obj: str
    tag: str
    link: list[str]
    execute: list[str]
    expected: list[str]


def managed_checks() -> list[ManagedCheck]:
    """Use identical relative paths, entry arguments and collector options everywhere."""
    examples = (ROOT / "compiler/examples").resolve()
    tests = (ROOT / "compiler/tests/ts").resolve()
    shared = runpy.run_path(str(tests / "cases.py"))
    cases = shared["CASES"]
    if not any(c.path.parent == tests / "corpus/test262" for c in cases):
        raise RuntimeError("missing Test262 suites")
    # GC accounting is VM-specific and has no Node oracle. It returns the
    # number of cells reclaimed after lexical exits, including labeled jumps.
    retention = shared["Case"](tests / "retention.ts", [], [42], budget=1000000,
                               stack=(1536, 1536, 1536), words=4096)
    checks = []
    for index, case in enumerate([*cases, retention]):
        base = tests if tests in case.path.parents else examples
        source = case.path.relative_to(base).as_posix()
        name = source.removesuffix(".ts")
        obj = "ts-combat.o" if name == "ts/combat" else f"case-{index}.o"
        run_args = ["--run", "output.advm", "--stats", "--repeat", str(len(case.results))]
        for arg in case.args:
            run_args.extend(("--arg", arg))
        if case.words is not None:
            run_args.extend(("--words", str(case.words)))
        if case.budget is not None:
            run_args.extend(("--budget", str(case.budget)))
        for level, size in enumerate(case.stack):
            for width in (16, 32):
                tag = f"{name} -O{level} gc{width}"
                link = [f"-O{level}", obj, "-L.", f"-lgc{width}", "-o", "output.advm"]
                if size:
                    link.extend(("--stack-words", str(size)))
                checks.append(ManagedCheck(source, obj, tag, link, run_args, list(map(str, case.results))))
    return checks


def managed_fixtures(build: Path) -> list[Path]:
    tests = ROOT / "compiler/tests/ts"
    lib = binaries(build, ["advtsc"])["advtsc"].parent / "lib"
    return [ROOT / "compiler/examples/ts", tests / "corpus", *sorted(tests.glob("*.ts")),
            lib / "libgc16.a", lib / "libgc32.a"]


def managed_profile(tmp: Path, checks: list[ManagedCheck]) -> dict:
    """Identify the staged source tree, collectors and per-program workload."""
    def digest(value) -> str:
        return hashlib.sha256(json.dumps(value, sort_keys=True).encode()).hexdigest()

    # A program may itself be imported by another test. Account for the
    # entire module tree without trying to reimplement TypeScript imports.
    inputs = {path.relative_to(tmp).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
              for pattern in ("**/*.ts", "libgc*.a") for path in tmp.glob(pattern) if path.is_file()}
    workloads = {}
    for check in checks:
        name = check.source.removesuffix(".ts")
        # Temporary object names depend on the order of unrelated fixtures.
        link = ["<object>" if arg == check.obj else arg for arg in check.link]
        workloads.setdefault(name, {})[check.tag] = (inputs[check.source], link, check.execute)
    return {"fixtures": {name: digest(commands) for name, commands in workloads.items()},
            "support": digest(inputs)}


def desktop_managed(invoke: Invoke, tmp: Path, checks: list[ManagedCheck]) -> dict:
    report = {}
    previous = None
    for check in checks:
        if check.obj != previous:
            invoke("advtsc", "-c", check.source, "-o", check.obj)
            obj = hashlib.sha256((tmp / check.obj).read_bytes()).hexdigest()
            previous = check.obj
        invoke("advtsc", *check.link)
        image = hashlib.sha256((tmp / "output.advm").read_bytes()).hexdigest()
        lines = invoke("advtsc", *check.execute, stats=True).splitlines()
        report[check.tag] = dict(advo=obj, advm=image,
                                 **execution_metrics(check.tag, lines, check.expected))
    return report


def read_managed(checks: list[ManagedCheck], records) -> dict:
    """Decode the single-shell tablet batch, rejecting missing or shifted records."""
    report = {}
    previous = None

    def digest(path):
        line = next(records, "")
        fields = line.split()
        if len(fields) != 2 or not re.fullmatch("[0-9a-f]{64}", fields[0]) or fields[1] != path:
            raise RuntimeError(f"bad {path} digest: {line!r}")
        return fields[0]

    for check in checks:
        if check.obj != previous:
            obj = digest(check.obj)
            previous = check.obj
        tag = next(records, "")
        if tag != check.tag:
            raise RuntimeError(f"expected {check.tag!r}, got {tag!r}")
        image = digest("output.advm")
        lines = [next(records, "") for _ in range(2 * len(check.expected) + 2)]
        report[tag] = dict(advo=obj, advm=image, **execution_metrics(tag, lines, check.expected))
    return report


def device_typescript(build: Path, tmp: Path, checks: list[ManagedCheck], fixtures: list[Path]) -> dict:
    """Check saved TS objects with both collector implementations on ARM64."""
    tests = ROOT / "compiler/tests/ts"
    rejections = runpy.run_path(str(tests / "rejected.py"))
    bounds = runpy.run_path(str(tests / "cases.py"))
    bad = tmp / "rejected"
    bad.mkdir()
    rejected = 0
    script = tmp / "typescript.sh"
    labels = []
    with script.open("w", encoding="utf-8") as out:
        print("set -eu", file=out)

        def expect(tag, command, expected):
            print("echo " + shlex.quote(tag), command, sep="\n", file=out)
            labels.append((tag, expected))

        def reject(command, reason):
            # Accept only a regular error exit. A process killed by a signal
            # might already have printed part of the expected diagnostic.
            print(f"status=0; {command} >log 2>&1 || status=$?", file=out)
            print(f"[ \"$status\" = 1 ] && grep -Fq -e {shlex.quote(reason)} log || {{", file=out)
            print(f"  echo {shlex.quote(command)} 'unexpected status or diagnostic:' \"$status\" >&2",
                  "  cat log >&2; exit 1; }", sep="\n", file=out)

        previous = None
        for check in checks:
            if check.obj != previous:
                print(f"./advtsc -c {shlex.quote(check.source)} -o {check.obj}", file=out)
                print(f"sha256sum {check.obj}", file=out)
                previous = check.obj
            print("echo " + shlex.quote(check.tag), file=out)
            print("./advtsc " + shlex.join(check.link), file=out)
            print("sha256sum output.advm", file=out)
            print(f"./advtsc {shlex.join(check.execute)} 2>stats || {{ cat stats >&2; exit 1; }}", file=out)
            print("cat stats", file=out)
            if check.source == "roots.ts":
                reject("./advtsc --run output.advm --words 4096 --budget 10000 --init-budget 100000",
                       "budget exhausted")
            if check.source == "aliasing.ts":
                # Reuse the linked program across heap sizes. Delay output
                # checks until after the common cross-platform records.
                for words in (4096, 65536 if "-lgc16" in check.link else 70000):
                    args = check.execute.copy()
                    args.remove("--stats")
                    args[args.index("--words") + 1] = str(words)
                    command = "./advtsc " + shlex.join(args)
                    tag = f"{check.tag} {words} cells"
                    print(f"echo {shlex.quote(tag)} >>extra", command + " >>extra", sep="\n", file=out)
                    labels.append((tag, check.expected))
        print("if [ -f extra ]; then cat extra; fi", file=out)
        for group in ("SYNTAX", "TYPES"):
            for name, (text, reason) in rejections[group].items():
                file = f"{group}-{name}.ts"
                (bad / file).write_text(text, encoding="utf-8")
                reject(f"./advtsc {shlex.quote('rejected/' + file)}", reason)
                rejected += 1
        # Exercise the internal runtime ABI, including a 512-node cycle,
        # fragmented free blocks and objects beyond the compact address range.
        print(f"./advtsc -c {bounds['COPY_BOUNDS'].name} -o bounds.o", file=out)
        print("./advtsc -c high.ts -o high.o", file=out)
        for level in range(3):
            expect(f"high -O{level}", f"./advtsc -O{level} high.o -L. -lgc32 --run --words 70000 "
                   "--init-budget 5000000", [42])
            for width in (16, 32):
                print(f"./advtsc -O{level} bounds.o -L. -lgc{width} -o bounds.advm", file=out)
                for index in bounds["INVALID_INDICES"]:
                    reject(f"./advtsc --run bounds.advm --arg {index}", "code 17")
                for entry, words in (("decide", 1024), ("chain", 4096), ("fragments", 1024),
                                     ("recycled", 1024), ("frontier", 1024), ("span", 1024),
                                     ("retry", 1024)):
                    expect(f"{entry} -O{level} gc{width}",
                           f"./advcc -O{level} --run --words {words} --budget 3000000 --entry {entry} "
                           f"--repeat 2 -L. gc.cpp -lgc{width}", [42, 42])
        # Run the same managed object at the two critical layout boundaries.
        for width, words in ((16, 65536), (32, 70000)):
            expect(f"gc{width} {words} cells", f"./advtsc --run ts-combat.o -L. -lgc{width} --words {words}",
                   [141])
        reject("./advtsc --run ts-combat.o -L. -lgc16 --words 65537", "code 16")
    files = [*fixtures, script, tests / "gc.cpp", bad]
    with android(build, ["advtsc", "advcc"], tmp, files) as (invoke, _):
        records = iter(invoke("/system/bin/sh", "typescript.sh", timeout=300).splitlines())
    report = read_managed(checks, records)
    for tag, expected in labels:
        actual = [next(records, "") for _ in range(1 + len(expected))]
        if actual != [tag, *map(str, expected)]:
            raise RuntimeError(f"{tag}: got {actual!r}, expected {expected}")
    if any(True for _ in records):
        raise RuntimeError("unexpected trailing advtsc output")
    print(f"android: {rejected} TS diagnostics, GC stress, budget and layout limits passed", flush=True)
    return report


def compare_managed(label: str, reference: dict, actual: dict) -> None:
    if actual.keys() != reference.keys():
        raise RuntimeError(f"{label}: TS case list differs: {sorted(reference.keys() ^ actual.keys())}")
    # A single unstable object can affect all six images. Show the
    # number of affected inputs per field even when details are capped.
    affected = {}
    details = []
    for tag, row in reference.items():
        for field, expected in row.items():
            value = actual[tag].get(field)
            if value != expected:
                affected.setdefault(field, set()).add(tag.rsplit(" -O", 1)[0])
                if len(details) < 12:
                    details.append(f"{tag}: {field} differs: Linux {expected}, target {value}")
    if affected:
        counts = ", ".join(f"{key}={len(cases)}" for key, cases in sorted(affected.items()))
        raise RuntimeError(f"{label}: TS programs with differences ({counts})\n" + "\n".join(details))


def check_managed(options, tmp: Path) -> None:
    checks = managed_checks()
    programs = {c.source for c in checks}
    external = sum(src.startswith("corpus/") for src in programs)
    print(f"TS: {len(programs)} cases including {external} upstream, {len(checks)} images", flush=True)
    staged = []
    for path in managed_fixtures(options.android_dir if options.android_only else options.host_dir):
        target = tmp / path.name
        if path.is_dir():
            shutil.copytree(path, target)
        else:
            shutil.copyfile(path, target)
        staged.append(target)
    profile = managed_profile(tmp, checks) if options.ts_report else {}
    if options.android_only:
        reference = device_typescript(options.android_dir, tmp, checks, staged)
        print("android: TS execution and costs checked", flush=True)
    else:
        host = linux(options.host_dir, ["advtsc"], tmp)
        reference = desktop_managed(host, tmp, checks)
        print("linux: TS execution and costs checked", flush=True)

        def compare(label, actual):
            compare_managed(label, reference, actual)
            print(f"{label}: TS ADVO, ADVM, results and costs match Linux", flush=True)

        if options.peer_dir:
            peer = linux(options.peer_dir, ["advtsc"], tmp)
            compare("peer", desktop_managed(peer, tmp, checks))
        if not options.skip_windows:
            wine = windows(options.win_dir, ["advtsc"], tmp, options.wine_tools)
            compare("windows", desktop_managed(wine, tmp, checks))
        if not options.skip_android:
            compare("android", device_typescript(options.android_dir, tmp, checks,
                                                 managed_fixtures(options.android_dir)))
    if options.ts_report:
        write_report(options.ts_report, {"schema": 1, "images": reference, **profile}, indent=2)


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
    parser.add_argument("--compare-corpus", nargs="+", metavar="SUITE",
                        help="compare C++ objects, images, results and costs across targets (or all suites)")
    parser.add_argument("--generated", type=int, default=0, metavar="COUNT",
                        help="include COUNT seeded expression programs in basic (default 0)")
    parser.add_argument("--seed", type=lambda s: int(s, 0),
                        help="first generated seed, as in compiler/tests/differential.py")
    parser.add_argument("--device-output", "--corpus-report", type=Path,
                        help="save a verified corpus batch for cost and differential checks")
    parser.add_argument("--device-batch", action="store_true",
                        help="use advcc_corpus to link all levels in one device process and collect costs")
    parser.add_argument("--device-codegen", action="store_true",
                        help="check generated opcodes, results and instruction costs on Android")
    parser.add_argument("--device-diagnostics", action="store_true",
                        help="check rejection codes and C++ diagnostics on Android")
    parser.add_argument("--device-ts", action="store_true",
                        help="also run managed TS examples and both GC layouts on Android")
    parser.add_argument("--ts", action="store_true",
                        help="compare managed objects, images, results and costs across selected targets")
    parser.add_argument("--ts-report", type=Path,
                        help="save verified TS digests, execution results and per-call fees as JSON")
    parser.add_argument("--skip-android", action="store_true")
    parser.add_argument("--skip-cli", action="store_true")
    parser.add_argument("--keep-going", action="store_true",
                        help="report independent failures within a unit/CLI run or advcc_corpus batch")
    parser.add_argument("--tests", nargs="*", choices=(*TESTS, "ts_system"), default=TESTS,
                        help="unit tests to run (empty for CLI only, ts_system is opt-in)")
    options = parser.parse_args()
    if options.android_only and (options.skip_android or options.peer_dir):
        parser.error("--android-only cannot be combined with --skip-android or --peer-dir")
    if options.device_suites and not options.android_only:
        parser.error("--device-suites requires --android-only")
    if options.compare_corpus and options.device_suites:
        parser.error("choose --device-suites or --compare-corpus")
    if options.generated < 0 or (options.seed is not None and not options.generated):
        parser.error("use a positive --generated count with --seed")
    if options.generated and not {"basic", "all"}.intersection(options.compare_corpus or options.device_suites or []):
        parser.error("--generated requires basic or all with --compare-corpus or --device-suites")
    if options.device_batch and not options.device_suites:
        parser.error("--device-batch requires --device-suites")
    if options.device_output and not (options.device_suites or options.compare_corpus):
        parser.error("a corpus report requires --device-suites or --compare-corpus")
    if options.device_ts and not options.android_only:
        parser.error("--device-ts requires --android-only")
    if options.ts_report and not (options.ts or options.device_ts):
        parser.error("--ts-report requires --ts or --device-ts")
    if (options.ts_report and options.device_output and
            options.ts_report.resolve() == options.device_output.resolve()):
        parser.error("--ts-report and --device-output must refer to different files")
    if options.device_codegen and not options.android_only:
        parser.error("--device-codegen requires --android-only")
    if options.device_diagnostics and not options.android_only:
        parser.error("--device-diagnostics requires --android-only")
    if options.skip_cli and not any((options.tests, options.device_suites, options.compare_corpus,
                                     options.device_ts, options.ts, options.device_codegen,
                                     options.device_diagnostics)):
        parser.error("no checks selected")

    names = [command(name)[0] for name in options.tests]
    if not options.skip_cli:
        names.extend(("advcc", "advar"))
    with tempfile.TemporaryDirectory(prefix="advcc-targets-") as directory:
        tmp = Path(directory)
        if options.device_diagnostics:
            device_diagnostics(options.android_dir, tmp)
        if options.device_codegen:
            device_codegen(options.android_dir, tmp)
        if options.device_ts or options.ts:
            check_managed(options, tmp)
        if options.compare_corpus:
            cross_corpus(options, tmp / "parity")
        if options.device_suites:
            device_corpus(options.android_dir, tmp, options.device_suites, options.device_output,
                          options.device_batch, generated=options.generated, seed=options.seed,
                          keep_going=options.keep_going)
        if not names:
            return
        host = None if options.android_only else linux(options.host_dir, names, tmp)
        fixtures = []
        if "ts_system" in options.tests:
            # Use identical archives on all targets. A C++-only build can
            # still run the default suite without a TS driver or runtime.
            build = options.android_dir if options.android_only else options.host_dir
            folder = binaries(build, ["advtsc"])["advtsc"].parent / "lib"
            for name in command("ts_system")[1:]:
                shutil.copyfile(folder / name, tmp / name)
                fixtures.append(tmp / name)
        if not options.skip_cli:
            (tmp / "check.cpp").write_text(SOURCE, encoding="ascii")
            (tmp / "weights.hpp").write_text("#pragma once\n#define COUNT 3\n", encoding="ascii")
            shutil.copytree(ROOT / "compiler/stdlib", tmp / "stdlib")
            fixtures.extend((tmp / "check.cpp", tmp / "weights.hpp", tmp / "stdlib"))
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
