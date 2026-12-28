#!/usr/bin/env python3
"""Compare C++20 initialization, assignment and destruction with native compilers."""
from __future__ import annotations

import argparse
from pathlib import Path
import subprocess
import tempfile

DECLARATIONS = """\
#include <type_traits>
struct A { int x; };
struct B : A { int y; };
struct P : private A {};
struct R { int& n; };
struct Q { const int n; };
struct E { explicit E(int); };
struct N { N(int); };
struct M { M() = default; M(M&&); };
struct C { C(const C&); C(C&&) = delete; };
struct O { operator int() const; };
struct V { explicit operator int() const; };
struct Secret { private: Secret(int); };
struct Hide { private: ~Hide(); };
struct Has { Hide value; };
struct Ref { int&& value; };
struct X { X(int*); X(double*); };
struct Value { int n; };
struct Locked {
    Locked(const Locked&) = delete;
    Locked(Locked&&) = delete;
};
template<class T> struct Source { operator T(); };
template<class T> struct ExplicitSource { explicit operator T(); };
using Fn = int(double);
"""

TYPES = (
    "int", "const int", "int&", "const int&", "int&&", "const int&&",
    "double", "double&", "bool", "int*", "const int*", "void*", "std::nullptr_t",
    "void", "Fn", "Fn*", "Fn&", "int[2]", "int[]", "int(&)[2]",
    "A", "B", "B&", "P", "A&", "const A&", "A*", "B*", "P*",
    "R", "Q", "E", "N", "M", "C", "O", "V", "Secret", "Hide", "Has", "Ref", "X",
)


def comparable(target: str, source: str) -> bool:
    # Clang 18 crashes while checking the private base in this aggregate.
    if (target, source) == ("B", "P"):
        return False
    # GCC 13 and Clang 18 differ on explicit conversions to a temporary
    # bound to a reference, and on direct binding through an aggregate.
    if source == "V" and target in ("const int&", "int&&", "const int&&"):
        return False
    return target != "const A&" or source not in (
        "int", "const int", "int&", "const int&", "int&&", "const int&&",
        "double", "double&", "bool", "O",
    )


def record_conversions() -> list[str]:
    cases = []
    for record in ("Value", "Locked"):
        targets = (record, f"{record}&", f"const {record}&", f"{record}&&")
        for result in targets:
            for target in targets:
                for wrapper in ("Source", "ExplicitSource"):
                    source = f"{wrapper}<{result}>&"
                    cases.append(f"std::is_convertible_v<{source}, {target}>")
                    # GCC 13 and Clang 18 disagree on explicit conversion
                    # to a temporary or an xvalue for a const lvalue ref.
                    if wrapper == "ExplicitSource" and (
                            result == record and target in (targets[2], targets[3])
                            or result == targets[3] and target == targets[2]):
                        continue
                    cases.append(f"std::is_constructible_v<{target}, {source}>")
    return cases


def expressions() -> list[str]:
    cases = [f"std::is_constructible_v<{target}>" for target in TYPES]
    cases.extend(f"std::is_constructible_v<{target}, {source}>"
                 for target in TYPES for source in TYPES if comparable(target, source))
    cases.extend(f"std::is_{op}_constructible_v<{target}>"
                 for op in ("move", "copy", "default") for target in TYPES)
    cases.extend(f"std::is_assignable_v<{target}, {source}>"
                 for target in TYPES for source in TYPES)
    cases.extend(f"std::is_{op}_assignable_v<{target}>"
                 for op in ("move", "copy") for target in TYPES)
    cases.extend(f"std::is_destructible_v<{target}>" for target in TYPES)
    cases.extend(record_conversions())
    return cases


def run(argv: list[str]) -> str:
    proc = subprocess.run(argv, text=True, capture_output=True, timeout=60)
    if proc.returncode:
        raise RuntimeError(f"{argv} returned {proc.returncode}\n{proc.stderr}")
    return proc.stdout


def reference(cases: list[str], work: Path, cxx: str, script: bool) -> str:
    src = work / "traits.cpp"
    exe = work / "native.exe"
    src.write_text(DECLARATIONS + 'extern "C" int putchar(int);\nint main(){\n' +
                   "".join(f"putchar({case} ? '1' : '0');\n" for case in cases) +
                   "}\n", encoding="utf-8")
    args = [cxx, "-std=c++20", "-pedantic-errors"]
    if script:
        args += ["-nostdinc++", "-I", str(Path(__file__).resolve().parents[1] / "stdlib")]
    run(args + [str(src), "-o", str(exe)])
    bits = run([str(exe)])
    if len(bits) != len(cases) or set(bits) - {"0", "1"}:
        raise RuntimeError(f"unexpected native output from {cxx}")
    return bits


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--advcc", required=True)
    parser.add_argument("--cxx", action="append")
    parser.add_argument("--check-headers", action="store_true")
    args = parser.parse_args()
    cases = expressions()
    with tempfile.TemporaryDirectory(prefix="advcc-traits-") as directory:
        work = Path(directory)
        expected = ""
        for cxx in args.cxx or ["c++"]:
            for script in range(1 + args.check_headers):
                bits = reference(cases, work, cxx, bool(script))
                if expected and expected != bits:
                    diff = [case for case, a, b in zip(cases, expected, bits) if a != b]
                    raise RuntimeError(f"{cxx}, script headers={bool(script)} disagrees on {diff}")
                expected = bits

        # Stay comfortably below the specialization limit. Each assertion
        # includes its expression for a useful failure even after cleanup.
        src = work / "checks.cpp"
        for start in range(0, len(cases), 64):
            checks = [f'static_assert({case} == {bit}, "{case}");\n'
                      for case, bit in zip(cases[start:start + 64], expected[start:start + 64])]
            src.write_text(DECLARATIONS + "".join(checks) + "int main() { return 0; }\n",
                           encoding="utf-8")
            run([args.advcc, "--check", str(src)])
    print(f"{len(cases)} trait queries passed")


if __name__ == "__main__":
    main()
