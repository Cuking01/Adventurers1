#!/usr/bin/env python3
"""Paired C++17 acceptance and rejection checks adapted from Clang SemaCXX.

Upstream llvmorg-18.1.8, clang/test/SemaCXX. Each test isolates the
referenced diagnostic, adds a valid control and moves the tested statement
to a separate line. Check the location, not vendor-specific wording.
See corpus/llvm/clang-notice and corpus/llvm/LICENSE.TXT.
"""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile
from typing import NamedTuple


class Pair(NamedTuple):
    name: str
    declarations: str
    setup: str
    valid: str
    invalid: str


# references.cpp, lines 49-102. Restrict cv qualifiers to const.
CASES = [
    Pair("temporary", "", "", "const double& r = 2.0;", "double& r = 2.0;"),
    Pair("conversion", "", "int i = 1;", "const double& r = i;", "double& r = i;"),
    Pair("const-list", "", "const int a = 2;", "const int& r{a};", "int& r{a};"),
    Pair("rvalue-list", "", "const int a = 2;", "const int&& r{2};", "const int&& r{a};"),
    Pair("unbound", "", "int n = 0;", "int& r = n;", "int& r;"),
    Pair("diamond", "struct A { int n; }; struct B : A {}; struct C : B, A {};", "C c{};",
         "B& b = c;", "A& a = c;"),
    Pair("overload-ref", "void func() {} void func(int) {}", "",
         "void (&call)(int) = func;", "int& call = {func};"),
    # overload-call.cpp, test_g and both test_base overloads. Use double/int
    # ranking and defined bodies so a linker error cannot mask a bad call.
    Pair("rank", "int g(int, double) {return 1;} int g(double, int) {return 2;}", "",
         "g(0, 1.0);", "g(0, 1);"),
    Pair("downcast", "struct A {}; struct B : A {}; void take(B*) {}", "A a; B b;",
         "take(&b);", "take(&a);"),
    Pair("downcast-ref", "struct A {}; struct B : A {}; void take(B&) {}", "A a; B b;",
         "take(b);", "take(a);"),
    # conditional-expr.cpp, test(), bit-fields and null pointer operands.
    Pair("void-arm", "void discard() {}", "bool b = true;",
         "b ? discard() : discard();", "b ? 0 : discard();"),
    Pair("void-first", "void discard() {}", "bool b = false;",
         "b ? discard() : discard();", "b ? discard() : 1;"),
    Pair("bit-address", "struct Bits { unsigned a:2, b:3; unsigned c, d; };",
         "Bits x{}; bool flag = false;",
         "auto p = &(flag ? x.c : x.d);", "auto p = &(flag ? x.a : x.b);"),
    Pair("nullptr", "", "bool b = true; int i = 1;",
         "auto p = b ? nullptr : &i;", "auto p = b ? nullptr : i;"),
    # decltype.cpp, undeclared names in type operands.
    Pair("decltype-name", "", "int n = 1;", "decltype(n) k = 0;", "decltype(unknown) k = 0;"),
]


def check(case: Pair, path: Path, command: str, vm: bool, bad: bool) -> str | None:
    source = [case.declarations, "int main() {", case.setup,
              case.invalid if bad else case.valid, "return 0;", "}"]
    path.write_text("\n".join(source) + "\n", encoding="utf-8")
    flags = ["--check"] if vm else [
        "-std=c++17", "-pedantic-errors", "-fsyntax-only", "-fdiagnostics-color=never"]
    proc = subprocess.run([command, *flags, path], text=True, capture_output=True,
                          env={**os.environ, "LC_ALL": "C"}, timeout=60)
    if not bad and proc.returncode == 0:
        return None
    # Reject crashes, command-line failures and errors elsewhere in the file.
    marker = re.escape(path.name) + r":4:\d+: " + (
        r"(?!warning:|note:).+" if vm else r"(?:fatal )?error:")
    if bad and proc.returncode == 1 and re.search(marker, proc.stderr):
        return None
    label = "invalid" if bad else "valid"
    return (f"{case.name} {label} ({command}, status {proc.returncode}): "
            + (proc.stderr.strip() or "no diagnostic"))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--advcc", type=Path)
    parser.add_argument("--cxx", action="append", default=[])
    args = parser.parse_args()
    commands = [(c, False) for c in args.cxx]
    if args.advcc:
        commands.append((str(args.advcc.resolve()), True))
    if not commands:
        parser.error("provide --advcc and/or --cxx")
    failures = 0
    with tempfile.TemporaryDirectory(prefix="advcc-sema-") as tmp:
        for command, vm in commands:
            for case in CASES:
                for bad in (False, True):
                    failure = check(case, Path(tmp) / (case.name + ".cpp"), command, vm, bad)
                    if failure:
                        failures += 1
                        print(failure)
    print(f"{len(commands)} compilers x {len(CASES)} pairs, {failures} failures")
    return int(bool(failures))


if __name__ == "__main__":
    raise SystemExit(main())
