#!/usr/bin/env python3
"""Run prebuilt advcc tests on Linux, Wine and Android and exchange ADVM images."""
from __future__ import annotations

import argparse
from contextlib import contextmanager
import hashlib
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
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


def run(*command, **kwargs) -> str:
    result = subprocess.run(command, text=True, errors="replace", capture_output=True,
                            timeout=90, **kwargs)
    if result.returncode:
        raise RuntimeError(f"{shlex.join(map(str, command))} exited {result.returncode}\n"
                           f"{result.stdout}{result.stderr}")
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

    def device(*args):
        return run(adb, "-s", serial, *args)

    abi = device("shell", "-T", "getprop ro.product.cpu.abi").strip()
    if abi != "arm64-v8a":
        raise RuntimeError(f"Expected Android arm64-v8a, got {abi!r}")
    remote = device("shell", "-T", "mktemp -d /data/local/tmp/advcc.XXXXXXXX").strip()
    if not re.fullmatch(r"/data/local/tmp/advcc\.[a-zA-Z0-9]{8}", remote):
        raise RuntimeError(f"Unexpected Android temporary path: {remote!r}")
    try:
        device("push", *paths.values(), *fixtures, remote + "/")
        device("shell", "-T", f"cd {remote} && chmod 700 {shlex.join(names)}")

        def invoke(name, *args):
            command = shlex.join(["./" + name, *args])
            return device("shell", "-T", f"cd {remote} && exec {command}")

        def pull(name):
            device("pull", f"{remote}/{name}", tmp / name)

        yield invoke, pull
    finally:
        device("shell", "-T", "rm", "-rf", remote)


def command(name: str) -> tuple[str, ...]:
    if name in ("host", "bench"):
        return f"advcc_{name}", "--check"
    return (f"advcc_{name}_test",)


def check(label: str, invoke: Invoke, host: Invoke, tmp: Path, options, pull=None) -> None:
    for name in options.tests:
        invoke(*command(name))
        print(f"{label}: {name} passed", flush=True)
    if options.skip_cli:
        return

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


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host-dir", type=Path, default=ROOT / "build/advcc")
    parser.add_argument("--peer-dir", type=Path, help="also test a second Linux build against the host")
    parser.add_argument("--win-dir", type=Path, default=ROOT / "build/win")
    parser.add_argument("--android-dir", type=Path, default=ROOT / "build/android/arm64-v8a")
    parser.add_argument("--wine-tools", type=Path, help="directory containing root/usr/lib and wine/")
    parser.add_argument("--skip-windows", action="store_true")
    parser.add_argument("--skip-android", action="store_true")
    parser.add_argument("--skip-cli", action="store_true")
    parser.add_argument("--tests", nargs="*", choices=TESTS, default=TESTS,
                        help="unit tests to run (empty for CLI only)")
    options = parser.parse_args()
    if not options.tests and options.skip_cli:
        parser.error("no checks selected")

    names = [command(name)[0] for name in options.tests]
    if not options.skip_cli:
        names.extend(("advcc", "advar"))
    with tempfile.TemporaryDirectory(prefix="advcc-targets-") as directory:
        tmp = Path(directory)
        host = linux(options.host_dir, names, tmp)
        fixtures = []
        if not options.skip_cli:
            (tmp / "check.cpp").write_text(SOURCE, encoding="ascii")
            (tmp / "weights.hpp").write_text("#pragma once\n#define COUNT 3\n", encoding="ascii")
            shutil.copytree(ROOT / "compiler/stdlib", tmp / "stdlib")
            fixtures = [tmp / "check.cpp", tmp / "weights.hpp", tmp / "stdlib"]
            shutil.copyfile(binaries(options.host_dir, ["advcc"])["advcc"].parent / "lib/libnew.a",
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
            fixtures.extend([tmp / "linux-arbiter.o", tmp / "liblinux.a"])
            fixtures.extend(tmp / f"linux-{stem}-{i}.advm" for stem in CASES for i in LEVELS)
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
