#!/usr/bin/env python3
"""Compare type traits and expression viability with native C++20 compilers."""
from __future__ import annotations

import argparse
import itertools
from pathlib import Path
import re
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
using MemberA = int (A::*)() const;
using MemberB = int (B::*)() const;
struct Incomplete;
template<class T> struct Box { T x; };
struct AnyResult { template<class T> operator T() const; };
struct RefResult { template<class T> operator T&(); };
struct PointerResult { template<class T> operator T*() const; };
struct ConstPointer { template<class T> operator const T*() const; };
struct BoxResult { template<class T> operator Box<T>() const; };
struct HiddenResult { private: template<class T> operator T() const; };
struct DeletedResult { template<class T> operator T() const = delete; };
struct LvalueOnly { template<class T> operator T() &; };
struct RvalueOnly { template<class T> operator T() &&; };
struct Constrained { template<class T> operator int() const; };
struct Overloaded { template<class T> operator T() const; operator int() const; };
struct PointerFirst {
    template<class T> operator T() const;
    template<class T> operator T*() const;
};
struct ValueOrRef {
    template<class T> operator T() const;
    template<class T> operator T&() const;
};
"""

# An unevaluated int expression is not a literal zero. Probing a dense
# mix of address kinds catches both false positives and hard errors that
# should have removed only a partial specialization.
ADDRESS_TYPES = (
    "int", "unsigned", "bool", "char", "double", "std::nullptr_t",
    "int*", "const int*", "double*", "int**", "void*", "Fn*",
    "A*", "B*", "int A::*", "int B::*", "MemberA", "MemberB", "C*", "Incomplete*",
)
OPERATORS = {
    "Equal": "{x} == {y}", "Distinct": "{x} != {y}", "Less": "{x} < {y}",
    "Either": "true ? {x} : {y}", "Add": "{x} + {y}", "Subtract": "{x} - {y}",
}
for name, expression in OPERATORS.items():
    operands = expression.format(x="std::declval<T&>()", y="std::declval<U&>()")
    DECLARATIONS += f"""
template<class T, class U, class = void> struct {name} : std::false_type {{}};
template<class T, class U> struct {name}<T, U, std::void_t<decltype({operands})>> : std::true_type {{}};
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


def conversion_templates() -> list[str]:
    cases = []
    names = ("AnyResult", "RefResult", "PointerResult", "ConstPointer", "BoxResult",
             "HiddenResult", "DeletedResult", "LvalueOnly", "RvalueOnly", "Constrained",
             "Overloaded", "PointerFirst", "ValueOrRef")
    # GCC and Clang disagree on rvalue-reference destinations when
    # conversion templates return both a value and an lvalue reference.
    targets = ("bool", "double", "int", "int&", "const int&", "int*", "const int*",
               "int* const&", "const int*&", "int**", "const int* const*", "void*",
               "int Value::*", "Value", "Value&", "const Value&", "Box<int>",
               "Box<int>&", "Box<int*>", "const Box<int>&")
    for name in names:
        for source in (name, f"{name}&", f"const {name}&", f"{name}&&"):
            for target in targets:
                cases.append(f"std::is_convertible_v<{source}, {target}>")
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
    cases.extend(conversion_templates())
    cases.extend(f"{name}<{a}, {b}>::value"
                 for name in OPERATORS for a in ADDRESS_TYPES for b in ADDRESS_TYPES)
    return cases


def special_members() -> tuple[str, list[str]]:
    """Compare implicit operations on classes and their nested subobjects."""
    # A protected operation may be available to a derived class but not to
    # one with a field of the same type. A deleted move and an unavailable
    # defaulted move participate differently in overload resolution.
    definitions = {
        "Plain": "int n;",
        "Mutable": "int n; T()=default; T(T&); T& operator=(T&);",
        "DeleteCopy": "T()=default; T(const T&)=delete;",
        "DeleteMove": "T()=default; T(const T&)=default; T(T&&)=delete;",
        "DeleteMoveAssign": "T& operator=(const T&)=default; T& operator=(T&&)=delete;",
        "CopyOnly": "T()=default; T(const T&);",
        "MoveOnly": "T()=default; T(T&&);",
        "Assignable": "T& operator=(const T&);",
        "MoveAssign": "T& operator=(T&&);",
        "Destruct": "~T(){}",
        "Protected": "protected: ~T()=default;",
        "Private": "private: T(const T&)=default; ~T()=default;",
        "Locked": "T()=delete; ~T()=delete;",
        "Ref": "int& n;",
        "Rref": "int&& n;",
        "Const": "const int n;",
        "Bit": "const unsigned n:2;",
        "ConstInit": "const int n=1;",
        "Templated": "template<class U> T(U&&);",
        "TemplateAssign": "template<class U> T& operator=(U&&);",
        "ForwardCopy": "T(const T&)=delete; template<class U> T(U&&);",
        "ForwardAssign": "T& operator=(const T&)=delete; template<class U> T& operator=(U&&);",
        "Explicit": "explicit T(const T&);",
        "ExplicitMove": "explicit T(T&&);",
        "NoConst": "T(const T&)=delete; T(T&);",
        "Unusual": "T(T&, int=1);",
        "PrivateDefault": "private: T()=default;",
        "PrivateCopy": "private: T(const T&)=default;",
        "ProtectedCopy": "protected: T(const T&)=default;",
        "ProtectedAssign": "protected: T& operator=(const T&)=default;",
        "NoMove": "T(T&&)=delete;",
        "NoMoveAssign": "T& operator=(T&&)=delete;",
        "Virtual": "virtual ~T()=default;",
        "Implicit": "virtual void f(){}",
        "Uninit": "const int& id;",
        "Alternative": "T& operator=(T);",
        "Self": "T& operator=(const T&) &&;",
        "ConstAssign": "const T& operator=(const T&) const;",
        "DeletedDefault": "T()=delete; int id=1;",
        "Conversion": "operator int() const;",
        "Opaque": "struct Empty {}; [[no_unique_address]] Empty value; int n;",
    }
    declarations = ["#include <type_traits>"]
    cases = []
    for name, body in definitions.items():
        forms = {
            name: "{ " + body + " }",
            "Derived" + name: ": T {}",
            "Field" + name: "{ T n; }",
            "Array" + name: "{ T n[2]; }",
            "ConstField" + name: "{ const T n; }",
        }
        for target, definition in forms.items():
            definition = re.sub(r"\bT\b", name, definition)
            declarations.append(f"struct {target} {definition};")
            cases.extend(f"std::is_{op}_v<{target}>" for op in (
                "default_constructible", "copy_constructible", "move_constructible",
                "copy_assignable", "move_assignable", "destructible", "aggregate"))
            cases.append(f"std::is_constructible_v<{target}, {target}&>")
            cases.append(f"std::is_assignable_v<{target}&, {target}&>")
    return "\n".join(declarations) + "\n", cases


def binding_queries() -> tuple[str, list[str]]:
    """Distinguish direct binding from binding a temporary after decay."""
    declarations = """\
#include <type_traits>
struct Base { int id; };
struct Derived : Base {};
using Array = int[3];
using Function = int(int);
using Member = int Base::*;
using DerivedMember = int Derived::*;
"""
    # A function lvalue can bind even to a function rvalue reference.
    # Arrays can bind directly, decay to pointers or initialize temporary
    # pointers. Nested qualification must respect every intermediate const.
    types = (
        "bool", "int*", "int*&", "int* const&", "int*&&",
        "const int*", "const int*&", "const int* const&", "const int*&&",
        "int**", "const int**", "const int* const*", "void*", "const void*",
        "Array", "Array&", "const Array&", "Array&&", "Function", "Function&",
        "Function&&", "Function*", "Function* const&", "Member", "DerivedMember",
    )
    # GCC 13 and Clang 18 disagree on a nested qualification change
    # from a pointer xvalue and on array construction through a reference.
    cases = []
    for source in types:
        for target in types:
            cases.append(f"std::is_assignable_v<{target}, {source}>")
            if source in ("int*", "int*&&") and target == "const int*&&":
                continue
            cases.append(f"std::is_convertible_v<{source}, {target}>")
            if source == "bool" and target in ("const Array&", "Array&&"):
                continue
            cases.append(f"std::is_constructible_v<{target}, {source}>")
    return declarations, cases


def binding_order() -> tuple[str, list[str]]:
    """Probe each pair of candidate overloads, including ambiguity."""
    groups = (
        (("int*&", "int*", "int* const&", "int(&)[3]", "const int*&", "const int*",
          "int*&&", "const int* const&"),
         ("int*", "int*&", "int* const&", "int*&&", "const int*", "const int* const&",
          "const int*&&", "void*", "const void*", "bool")),
        (("int**&", "int**", "int* const*&", "int* const*", "const int**&", "const int**",
          "int*(&)[3]", "const int* const*"),
         ("int**", "int**&", "int** const&", "int* const*", "const int* const*",
          "const int* const* const&", "void*", "const void*", "bool")),
        (("D*&", "D*", "const D*&", "const D*", "B*&", "B*", "const B*&", "const B*"),
         ("B*", "const B*", "B* const&", "const B* const&", "B*&&", "const B*&&",
          "void*", "const void*", "bool")),
    )
    declarations = ["#include <type_traits>", "struct B{}; struct D : B {};"]
    cases = []
    for sources, targets in groups:
        for first, second in itertools.combinations(targets, 2):
            i = len(declarations)
            call = f"f{i}(std::declval<T>())"
            declarations.append(f"""
int f{i}({first});
double f{i}({second});
template<class T> constexpr int query{i}() {{
    if constexpr (requires {{ {call}; }})
        return std::is_same_v<decltype({call}), int> ? 1 : 2;
    else return 0;
}}
""")
            for source in sources:
                # Exclude the combinations on which GCC 13 and Clang 18
                # disagree. A 0 result means neither candidate wins.
                pair = {first, second}
                if (source in ("int*", "int*&&") and "const int*&&" in pair and
                        pair.isdisjoint({"int*", "int* const&", "int*&&"})):
                    continue
                if source == "B*" and "const B*&&" in pair and pair.isdisjoint({"B*", "B* const&", "B*&&"}):
                    continue
                if source in ("int**&", "int**") and pair == {"int* const*", "const int* const* const&"}:
                    continue
                for winner in (1, 2):
                    cases.append(f"(query{i}<{source}>() == {winner})")
    return "\n".join(declarations), cases


def requirements() -> tuple[str, list[str]]:
    # The same syntax must work both for a valid expression and when
    # substitution fails. Include no-storage parameters, non-const proxies,
    # unrelated records, inaccessible and deleted functions and arrays.
    declarations = """
struct Empty {};
struct Entry { using Key = int; int id; int fetch(int); };
struct Hidden { private: using Key = int; int id; int fetch(int); };
struct Ignore { void fetch(int)=delete; };
struct Proxy { operator int&(); };
struct Boolean { explicit operator bool() const; };
struct Token { explicit Token(int); };
struct Accept { Accept(int); };
struct Never { Never(int)=delete; };
struct Const { const int id; };
struct Ptr { int* operator->(); int& operator*(); Ptr& operator++(); };
struct Callable { double operator()(int) const; };
struct Cursor { Cursor& operator++(); Cursor operator++(int); int& operator*(); int& operator[](int); };
struct Capture { int& operator=(int); };
struct Box { int id; };
using Data = int Box::*;
using Fn = int(*)(int);
enum Color { red, blue };
enum class Phase { day, night };
using Triple = int[3];
int fetch(const Entry&);
"""
    types = (
        "int", "const int", "unsigned", "bool", "double", "char", "int*", "const int*", "void*",
        "Triple", "Data", "Fn", "Color", "Phase", "Empty", "Entry", "Hidden", "Ignore", "Proxy",
        "Boolean", "Token", "Accept", "Never", "Const", "Ptr", "Callable", "Cursor", "Capture", "Box",
        "void",
    )
    expressions = (
        "typename T::Key", "a.id", "a.fetch(1)", "a.fetch()", "fetch(a)", "a(1)",
        "a()", "a[0]", "a[b]", "*a", "&a", "!a",
        "~a", "+a", "-a", "++a", "a++", "--a",
        "a--", "a+b", "a-b", "a*b", "a/b", "a%b",
        "a&b", "a^b", "a|b", "a<<b", "a==b", "a!=b",
        "a<b", "a+b*2", "a+1", "1+a", "a=b", "a=1",
        "a=0", "a+=1", "a-=b", "a*=1", "a&&b", "a||b",
        "a && true", "false || a", "a?0:1", "true?a:b", "a,b", "(void)a",
        "T{}", "T{1}", "T{1.5}", "T{a}", "T{a,b}", "T{nullptr}",
        "T(1)", "T(a)", "T(1,2)", "sizeof(a)", "sizeof(T)", "alignof(T)",
        "requires sizeof(T)>0", "requires requires {a.id;}", "{a.id}", "{++a}", "a->id",
    )
    cases = []
    for i, expr in enumerate(expressions):
        declarations += (f"template<class T> constexpr bool probe{i} = "
                         f"requires (T& a, T& b) {{ {expr}; }};\n")
        for t in types:
            # GCC 13 and Clang 18 disagree on this array functional cast.
            if (expr, t) != ("T(1)", "Triple"):
                cases.append(f"probe{i}<{t}>")
    return declarations, cases


def ordering() -> tuple[str, list[str]]:
    """Probe overload resolution and ambiguity through dependent calls."""
    decl = [
        "template<class T> concept A = requires(T x){ x.a; };",
        "template<class T> concept B = requires(T x){ x.b; };",
        "template<class T> concept C = requires(T x){ x.c; };",
        "template<class T> concept AB = A<T> && B<T>;",
        "template<class T> concept Either = B<T> || C<T>;",
    ]
    for mask in range(8):
        fields = "".join(f"int {c};" for bit, c in enumerate("abc") if mask & (1 << bit))
        decl.append(f"struct S{mask}{{{fields}}};")
    tests = []
    # Constrained overloads can be inapplicable, strictly ordered or
    # ambiguous. requires distinguishes ambiguity from the fallback.
    formulas = [
        "A<T>", "B<T>", "C<T>", "A<T> || B<T>", "AB<T>", "Either<T>",
        "AB<T> && C<T>", "A<T> && Either<T>", "AB<T> || C<T>",
        "(A<T> || B<T>) && Either<T>", "A<T> || Either<T>",
    ]
    for i, left in enumerate(formulas):
        for j, right in enumerate(formulas[:i]):
            name = f"f{i}_{j}"
            decl += [
                f"template<class T> constexpr int {name}(T){{return 0;}}",
                f"template<class T> requires ({left}) constexpr int {name}(T){{return 1;}}",
                f"template<class T> requires ({right}) constexpr int {name}(T){{return 2;}}",
                f"template<class T> constexpr int test{name}(T x){{"
                f"if constexpr (requires{{{name}(x);}}) return {name}(x); else return 3;}}",
            ]
            for mask in range(8):
                tests += [f"((test{name}(S{mask}{{}}) & {bit}) != 0)" for bit in (1, 2)]
    return "\n".join(decl) + "\n", tests


def library_concepts() -> tuple[str, list[str]]:
    declarations = """#include <concepts>
struct Base {};
struct Derived : Base {};
struct Private : private Base {};
struct Hidden { private: ~Hidden() {} };
struct Construct { explicit Construct(int); };
struct NoCopy { NoCopy(const NoCopy&) = delete; };
struct Move { Move(Move&&); };
struct ReadOnly { const int n; };
struct Explicit { explicit operator bool() const; };
struct Equal { bool operator==(const Equal&) const; };
struct Less { bool operator<(const Less&) const; };
struct Pair { int a; bool operator==(const Pair&) const = default; };
struct Key { int n; int score() const; };
struct Valid { bool operator()(int) const; };
struct Filter { Explicit operator()(double) const; };
struct Rank { int operator()(int, int) const; };
using Fn = int(int);
using Check = bool(*)(const Key&);
using Binary = bool(*)(const Key&, const Key&);
using Field = int Key::*;
using Method = int(Key::*)()const;
"""
    types = ("int", "unsigned", "bool", "const int", "double", "int&", "int&&", "const int&",
             "int*", "const int*", "int**", "void*", "void", "Base", "Derived", "Private", "Hidden",
             "Construct", "NoCopy", "Move", "ReadOnly", "Explicit", "Equal", "Less", "Pair", "Key",
             "Valid", "Filter", "Rank", "Check", "Binary", "Field", "Method", "Fn", "Fn&")
    unary = ("integral", "signed_integral", "unsigned_integral", "floating_point", "destructible",
             "constructible_from", "move_constructible", "copy_constructible", "equality_comparable",
             "totally_ordered", "movable", "copyable", "default_initializable", "semiregular",
             "regular", "swappable")
    # Group by operand to reuse specializations within each source batch.
    result = [f"std::{q}<{t}>" for t in types for q in unary]
    operands = ("int", "const int&", "int&&", "int*", "const int*", "int(&)[3]",
                "const int(&)[3]", "int(&)[2]", "Base&", "const Derived&", "Private&", "void")
    binary = ("common_reference_with", "common_with", "assignable_from",
              "equality_comparable_with", "totally_ordered_with", "swappable_with")
    result += [f"std::{q}<{t},{u}>" for t in operands for u in operands for q in binary]
    for fn in ("Fn", "Check", "Binary", "Field", "Method", "Valid", "Filter", "Rank", "int"):
        for args in ("", ",int", ",int,int", ",double", ",Key", ",Key&", ",const Key*", ",Key,Key"):
            result += [f"std::{c}<{fn}{args}>" for c in ("invocable", "predicate")]
        for first in ("int", "Key", "const Key&"):
            for second in ("int", "Key", "const Key&"):
                result.append(f"std::relation<{fn},{first},{second}>")
    return declarations, result



def run(argv: list[str]) -> str:
    proc = subprocess.run(argv, text=True, capture_output=True, timeout=60)
    if proc.returncode:
        raise RuntimeError(f"{argv} returned {proc.returncode}\n{proc.stderr}")
    return proc.stdout


def reference(declarations: str, cases: list[str], work: Path, cxx: str, script: bool) -> str:
    src = work / "traits.cpp"
    exe = work / "native.exe"
    src.write_text(declarations + 'extern "C" int putchar(int);\nint main(){\n' +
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


def verify(args: argparse.Namespace, declarations: str, cases: list[str]) -> int:
    with tempfile.TemporaryDirectory(prefix="advcc-traits-") as directory:
        work = Path(directory)
        expected = ""
        for cxx in args.cxx or ["c++"]:
            for script in range(1 + args.check_headers):
                bits = reference(declarations, cases, work, cxx, bool(script))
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
            src.write_text(declarations + "".join(checks) + "int main() { return 0; }\n",
                           encoding="utf-8")
            run([args.advcc, "--check", str(src)])
    return len(cases)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--advcc", required=True)
    parser.add_argument("--cxx", action="append")
    parser.add_argument("--check-headers", action="store_true")
    matrix = parser.add_mutually_exclusive_group()
    matrix.add_argument("--bindings-only", action="store_true",
                        help="run only the optional pointer, reference and array binding matrix")
    matrix.add_argument("--special-members-only", action="store_true",
                        help="run only the optional implicit and defaulted member matrix")
    args = parser.parse_args()
    if args.special_members_only:
        count = verify(args, *special_members())
        print(f"{count} special member queries passed")
        return
    if args.bindings_only:
        count = verify(args, *binding_queries())
        orders = verify(args, *binding_order())
        print(f"{count} binding queries and {orders // 2} overloads passed")
        return
    traits = verify(args, DECLARATIONS, expressions())
    probes = verify(args, *requirements())
    orders = verify(args, *ordering())
    concepts = verify(args, *library_concepts())
    print(f"{traits} trait queries, {probes} requirements, {orders // 2} overloads and {concepts} concepts passed")


if __name__ == "__main__":
    main()
