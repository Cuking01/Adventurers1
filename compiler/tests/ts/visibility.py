"""Compare lexical access and receiver checks with strict TypeScript.

Run on a native compiler with --advtsc or batch all snippets on an Android
compiler with --android-dir. Both paths check the same independent expectations.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import re
import runpy
import subprocess
import tempfile

LEVELS = ("private", "protected", "public")
PARENTS = {"A": "", "B": "A", "C": "A", "D": "B"}
ROOT = Path(__file__).resolve().parents[3]


def cases():
    for access in LEVELS:
        for kind, member, use in (("field", "n=2;", "n"),
                                  ("get", "get n(){return 2;}", "n"),
                                  ("call", "n(){return 2;}", "n()")):
            prefix = f"{access}_{kind}"
            for scope in ("A", "B", "D", "global"):
                for receiver in PARENTS:
                    method = f"read(x:{receiver}){{return x.{use};}}"
                    text = ""
                    for name, parent in PARENTS.items():
                        base = " extends " + parent if parent else ""
                        body = access + " " + member if name == "A" else ""
                        if scope == name:
                            body += method
                        text += f"class {name}{base}{{{body}}}\n"
                    if scope == "global":
                        text += "function " + method
                    inside = receiver == scope or (scope == "B" and receiver == "D")
                    ok = access == "public" or scope == "A" or (access == "protected" and inside)
                    yield f"{prefix}_{scope}_{receiver}", text, ok
            if kind == "field":
                continue
            pair = f"class A{{{access} {member}}}class B extends A"
            for new in LEVELS:
                ok = access != "private" and LEVELS.index(new) >= LEVELS.index(access)
                yield f"{prefix}_override_{new}", pair + f"{{{new} override {member}}}", ok
            yield prefix + "_super", pair + f"{{read(){{return super.{use};}}}}", access != "private"
        for scope in ("A", "B", "global"):
            method = "make(){return new A();}"
            text = f"class A{{{access} constructor(){{}}" + (method if scope == "A" else "") + "}"
            if scope == "B":
                text += "class B extends A{" + method + "}"
            if scope == "global":
                text += "function " + method
            ok = scope == "A" or access == "public" or (access == "protected" and scope == "B")
            yield f"{access}_ctor_{scope}", text, ok


def reference(tsc: str, folder: Path, names: list[str]) -> set[str]:
    run = subprocess.run([tsc, "--noEmit", "--pretty", "false", "--strict", "--skipLibCheck",
                          "--target", "es2020", "--lib", "es2023", "--module", "commonjs", *names],
                         cwd=folder, capture_output=True, text=True, timeout=120)
    rejected = set()
    for line in run.stdout.splitlines():
        if "error TS" not in line:
            continue
        match = re.fullmatch(r"(\w+\.ts)\(\d+,\d+\): error TS(2341|2415|2445|2446|267[345]): .*", line)
        if not match or match[1] not in names:
            raise RuntimeError(line)
        rejected.add(match[1])
    if run.returncode != 2 or not rejected:
        raise RuntimeError(f"tsc status {run.returncode}: {run.stderr[:500]}")
    return rejected


def check(name: str, code: int, error: str) -> bool:
    if code == 0:
        return False
    reasons = ("private member", "protected member", "private method", "private constructor",
               "override signature mismatch")
    if code != 1 or name not in error or not any(reason in error for reason in reasons):
        raise RuntimeError(f"{name}: status {code}: {error[:500]}")
    return True


def native(exe: Path, folder: Path, names: list[str]) -> set[str]:
    rejected = set()
    for name in names:
        run = subprocess.run([exe.resolve(), "-c", name, "-o", "check.o"], cwd=folder, timeout=30,
                             capture_output=True, text=True)
        if check(name, run.returncode, run.stderr):
            rejected.add(name)
    return rejected


def device(build: Path, folder: Path, names: list[str]) -> set[str]:
    target = runpy.run_path(str(ROOT / "tools/test-advcc-targets.py"))
    script = folder.parent / "check.sh"
    script.write_text("""set -eu
for file in inputs/*.ts; do
    status=0
    ./advtsc -c "$file" -o check.o 2>diagnostic || status=$?
    echo "${file#inputs/} $status $(head -1 diagnostic)"
done
""")
    with target["android"](build, ["advtsc"], folder.parent, [script, folder]) as (invoke, _):
        lines = invoke("/system/bin/sh", "check.sh", timeout=180).splitlines()
    rejected, seen = set(), set()
    for line in lines:
        name, status, *message = line.split(maxsplit=2)
        if name in seen or name not in names:
            raise RuntimeError(f"unexpected device result: {line[:250]}")
        seen.add(name)
        if check(name, int(status), message[0] if message else ""):
            rejected.add(name)
    if seen != set(names):
        raise RuntimeError(f"missing device results: {sorted(set(names) - seen)}")
    return rejected


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--advtsc", type=Path)
    group.add_argument("--android-dir", type=Path)
    parser.add_argument("--tsc", default="tsc")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        folder = Path(temp) / "inputs"
        folder.mkdir()
        names, expected = [], set()
        for label, source, ok in cases():
            name = label + ".ts"
            names.append(name)
            (folder / name).write_text("export " + source + "\nexport function decide(){return 42;}\n")
            if not ok:
                expected.add(name)
        if len(names) != len(set(names)):
            raise RuntimeError("duplicate visibility case")
        oracle = reference(args.tsc, folder, names)
        if oracle != expected:
            raise RuntimeError(f"tsc disagrees on {sorted(oracle ^ expected)}")
        if args.advtsc:
            actual = native(args.advtsc, folder, names)
        else:
            actual = device(args.android_dir, folder, names)
        if actual != expected:
            raise RuntimeError(f"advtsc disagrees on {sorted(actual ^ expected)}")
        print(f"Visibility matched strict tsc for {len(names)} cases, {len(expected)} rejected")


if __name__ == "__main__":
    main()
