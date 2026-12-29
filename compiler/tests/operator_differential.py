#!/usr/bin/env python3
"""Compare competing member and free operator overloads with C++20 compilers."""
from __future__ import annotations

import argparse
import concurrent.futures
import itertools
from pathlib import Path
import subprocess
import tempfile


def programs():
    qualifiers = ("", "const", "&", "const &", "&&", "const &&")
    receivers = ("@", "@&", "const @&", "@&&", "const @&&")
    expressions = ("x", "cx", "B{}", "static_cast<const B&&>(cx)")
    # Derived-to-base conversions, object cv/ref and ordinary vs template.
    signatures = (("int", "int"), ("double", "int"), ("int", "double"),
                  ("T", "int"), ("int", "T"), ("T", "T"))
    for owner, qual, recv, (m, f), obj in itertools.product(
            ("A", "B"), qualifiers, receivers, signatures, expressions):
        member = "template<class T> " if m == "T" else ""
        free = "template<class T> " if f == "T" else ""
        yield (f"struct A {{ {member}constexpr int operator-({m}) {qual} {{return 1;}} }};\n"
               f"struct B : A {{}};\n"
               f"{free}constexpr int operator-({recv.replace('@', owner)}, {f}) {{return 2;}}\n",
               obj, "@ - 1")

    # Partial ordering needs the member's implicit object as an extra
    # parameter. The right operand remains a pointer lvalue throughout.
    signatures = (("P", "P*"), ("P*", "P"), ("P", "P"), ("const P&", "P"),
                  ("P", "const P&"), ("P&", "P"))
    for owner, qual, recv, (m, f), obj in itertools.product(
            ("A", "A<int>"), qualifiers, receivers + ("T", "T&", "const T&"),
            signatures, expressions[:3]):
        prefix = "template<class V> " if owner != "A" else ""
        parameters = "class T, class P" if "T" in recv else "class P"
        yield (f"{prefix}struct A {{ template<class P> constexpr int operator-({m}) {qual}"
               f" {{return 1;}} }};\nusing B = {owner};\n"
               f"template<{parameters}> constexpr int operator-({recv.replace('@', owner)}, {f})"
               " {return 2;}\n", obj, "@ - p")


def comparisons():
    # Keep the operator expression dependent in the native requires check,
    # but spell it directly for the VM so a rejection also needs a diagnostic.
    expressions = ("@ == 1", "1 == @", "@ != 1", "1 != @")
    for family, variation in itertools.product(
            ("member", "free", "friend", "member_template", "free_template"),
            ("alone", "matching", "different", "deleted", "integer")):
        def function(unequal: bool) -> str:
            member = family.startswith("member")
            template = family.endswith("_template")
            t = "U" if unequal else "T"
            suffix = " const" if member else ""
            intro = f"template<class {t}> " if template else "friend " if family == "friend" else ""
            param = t if template else "int"
            if unequal and variation == "different":
                param = t + "*" if template else "double"
            if not member:
                param = "B, " + param
            symbol = "!=" if unequal else "=="
            result = "int" if not unequal and variation == "integer" else "bool"
            body = "{ return false; }" if unequal else "{ return true; }"
            if unequal and variation == "deleted":
                body = "= delete;"
            return f"{intro}constexpr {result} operator{symbol}({param}){suffix} {body}\n"

        functions = function(False)
        if variation in ("matching", "different", "deleted"):
            functions += function(True)
        declaration = ("struct B {};\n" + functions if family.startswith("free")
                       else "struct B {\n" + functions + "};\n")
        for expr in expressions:
            yield declaration, "x", f"({expr}) ? 2 : 1"

    # In a mixed member/free match, partial ordering should compare the
    # receiver with the parameter occupying its position after reversal.
    for member, free, rhs in (("T", "U*", "p"), ("T*", "U", "p"), ("T", "U", "p"),
                              ("T", "Box<U>", "Box<int>{}"),
                              ("const T&", "const Box<U>&", "Box<int>{}")):
        for obj, receiver in itertools.product(("x", "cx", "B{}"), ("B", "const B&")):
            declaration = ("template<class T> struct Box {};\n"
                           "struct B { template<class T> constexpr bool operator==("
                           f"{member}) const {{ return false; }} }};\n"
                           f"template<class U> constexpr bool operator==({free}, {receiver})"
                           " { return true; }\n")
            for expr in expressions:
                yield declaration, obj, f"({expr.replace('1', rhs)}) ? 2 : 1"

    for direct, spaceship in (("double", "int"), ("int", "double"), ("int", "int")):
        for op, reverse in (("<", ">"), ("<=", ">="), (">", "<"), (">=", "<=")):
            order = -1 if op[0] == "<" else 1
            declaration = ("struct B { constexpr int operator<=>(" + spaceship + ") const"
                           f" {{ return {order}; }} }};\n"
                           f"constexpr bool operator{op}(B, {direct}) {{ return false; }}\n"
                           f"constexpr bool operator{reverse}({direct}, B) {{ return false; }}\n")
            for expr in (f"@ {op} 1", f"1 {reverse} @"):
                yield declaration, "x", f"({expr}) ? 2 : 1"


LOCALS = "B x{}; const B cx{};"


def reference(cases, directory, cxx):
    # A dependent requires-expression distinguishes a rejected expression
    # from any unexpected failure to compile the oracle itself.
    lines = ['extern "C" int putchar(int);']
    for i, (declaration, obj, expression) in enumerate(cases):
        expr = expression.replace("@", "static_cast<X&&>(value)")
        lines += [f"namespace Case{i} {{", declaration,
                  "template<class X> int probe(X&& value) { int* p = nullptr;",
                  f"if constexpr (requires {{ {expr}; }}) return {expr}; else return 0; }}",
                  f"int run() {{ {LOCALS} return probe({obj}); }}", "}"]
    lines.append("int main() {")
    lines.extend(f"putchar('0' + Case{i}::run());" for i in range(len(cases)))
    lines.append("}")
    src, exe = directory / "reference.cpp", directory / "native.exe"
    src.write_text("\n".join(lines), encoding="utf-8")
    subprocess.run([cxx, "-std=c++20", "-pedantic-errors", "-w", str(src), "-o", str(exe)],
                   check=True, timeout=120)
    result = subprocess.check_output([str(exe)], text=True, timeout=10)
    if len(result) != len(cases) or set(result) - set("012"):
        raise RuntimeError(f"invalid output from {cxx}")
    return result


def check(advcc, directory, i, case, expected):
    decl, obj, expression = case
    expr = expression.replace("@", obj)
    source = (decl + f"constexpr int run() {{ {LOCALS} int* p = nullptr; return {expr}; }}\n"
              f"static_assert(run() == {expected});\nint main() {{ return run(); }}\n")
    path = directory / f"case{i}.cpp"
    path.write_text(source, encoding="utf-8")
    try:
        result = subprocess.run([advcc, "-O2", "--run", str(path)], text=True, capture_output=True,
                                timeout=15)
    finally:
        path.unlink()
    if expected == "0":
        errors = ("no matching", "ambiguous")
        if "operator==" in decl:
            errors += ("use of deleted function", "rewritten operator== must return bool")
        if result.returncode == 1 and any(text in result.stderr for text in errors):
            return
    elif result.returncode == 0 and result.stdout.strip() == expected:
        return
    raise RuntimeError(f"case {i} expected {expected}, got {result.returncode}\n"
                       f"{result.stdout}{result.stderr}\n{source}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--advcc", required=True)
    parser.add_argument("--cxx", action="append", required=True, help="repeat for each native compiler")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--group", choices=("original", "comparisons", "all"), default="all")
    args = parser.parse_args()
    if len(set(args.cxx)) < 2 or args.jobs < 1:
        parser.error("supply at least two different --cxx commands and a positive --jobs")
    cases = list(programs()) if args.group != "comparisons" else []
    if args.group != "original":
        cases.extend(comparisons())
    with tempfile.TemporaryDirectory(prefix="advcc-operators-") as tmp:
        directory = Path(tmp)
        answers = [reference(cases, directory, cxx) for cxx in args.cxx]
        common = [(i, case, votes[0]) for i, (case, votes) in enumerate(zip(cases, zip(*answers)))
                  if len(set(votes)) == 1]
        if not common:
            raise RuntimeError("no common reference results")
        with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
            work = [pool.submit(check, args.advcc, directory, *test) for test in common]
            for task in work:
                task.result()
    print(f"{len(common)}/{len(cases)} shared operator results passed, "
          f"{len(cases) - len(common)} native disagreements excluded")


if __name__ == "__main__":
    main()
