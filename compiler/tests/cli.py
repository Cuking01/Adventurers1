"""Exercise the standalone tools as a user, including source and binary error paths."""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


def relocated(exe: Path, root: Path) -> None:
    # Use a deliberately incomplete installation. Falling back to the
    # build machine's headers would incorrectly make <array> available.
    prefix = root / "临时 install"
    binary = prefix / "bin"
    headers = prefix / "share" / "advcc" / "include"
    binary.mkdir(parents=True)
    headers.mkdir(parents=True)
    shutil.copy2(exe, binary / exe.name)
    (headers / "installed.hpp").write_text("#define RESULT 81\n")
    work = root / "client"
    work.mkdir()
    (work / "stdlib").mkdir()
    (work / "stdlib" / "installed.hpp").write_text("#error wrong directory\n")
    (work / "use.cpp").write_text("""#include <installed.hpp>
#if __has_include(<array>)
#error mixed library roots
#endif
int main() { return RESULT; }
""")
    env = os.environ.copy()
    env["PATH"] = os.pathsep.join([str(binary), str(exe.parent), env.get("PATH", "")])
    command = [exe.name, "--run", "use.cpp"]
    if os.name == "nt":
        # CreateProcess searches the parent PATH. Resolve the name in the
        # child instead, with the same PATH and directory the user sees.
        command = ["cmd.exe", "/d", "/c", *command]
    result = subprocess.run(command, cwd=work, env=env, capture_output=True, text=True,
                            errors="replace", timeout=15)
    if result.returncode or result.stdout != "81\n":
        raise RuntimeError(f"relocated CLI did not use installed headers: {result}")


def tests(exe: Path, root: Path) -> None:
    def run(*args: object, fails: bool = False, contains: str = "") -> str:
        command = [str(exe), *map(str, args)]
        result = subprocess.run(command, cwd=root, capture_output=True, text=True,
                                errors="replace", timeout=15)
        if (result.returncode != 0) != fails or contains not in result.stderr:
            raise RuntimeError(
                f"{command} returned {result.returncode}\n{result.stdout}\n{result.stderr}"
            )
        return result.stdout

    def output(expected: str, *args: object) -> None:
        actual = run(*args)
        if actual != expected:
            raise RuntimeError(f"wrong stdout for {args}: wanted {expected!r}, got {actual!r}")

    warnings = root / "warnings.cpp"
    warnings.write_text("""[[nodiscard("check before spending")]] int cost(){return 7;}
int main(){cost(); int reserve=10; return 5;}
""")
    run("--check", warnings, contains="check before spending")
    run("-Wall", warnings, contains="[-Wunused-variable]")
    rejected = root / "rejected.advm"
    run("-Werror", "--run", warnings, "-o", rejected, fails=True, contains="error: ignoring")
    if rejected.exists():
        raise RuntimeError("-Werror wrote an image after a warning")
    output("5\n", "-Wall", "-Werror", "-w", "--run", warnings)
    warnings.write_text("int main(){int x;return 1;}")
    run("-Werror", warnings)
    run("-Wall", "-Werror", warnings, fails=True, contains="[-Wunused-variable]")

    inc = root / "headers"
    inc.mkdir()
    (inc / "setup.hpp").write_text('#include "local.hpp"\nint initial() { return SEED; }\n')
    (inc / "local.hpp").write_text("#pragma once\n#define SEED 101\n")
    source = root / "test.cpp"
    source.write_text("""#include <setup.hpp>
int counter = initial();
void init() { counter += 2; }
int decide(int x) { counter += x; return counter; }
double identity(double x) { return x; }
unsigned add(unsigned a, unsigned b) { return a+b; }
int main() { return -17; }
""")
    heap = root / "heap.cpp"
    heap.write_text("""#define ADVCC_HEAP_CELLS 10
#include <new>
int total = 0;
int* saved = new int(10);
int decide(int n) {
    auto a = new int[n]{3, 4};
    total += ++*saved + a[0] + a[1];
    delete[] a;
    return total;
}
""")
    placement = root / "placement.cpp"
    placement.write_text("int main(){ int x=0; return *new (&x) int(7); }\n")
    exhausted = root / "exhausted.cpp"
    exhausted.write_text("""#include <new>
void* operator new(unsigned) { return nullptr; }
struct T { T() { __adv_trap(99); } };
int raw() { return ::operator new(sizeof(T)) == nullptr; }
int main() { return new T == nullptr; }
""")
    custom = root / "custom.cpp"
    custom.write_text("""int storage[64];
int used;
void* operator new(unsigned n) { used += n; return storage; }
void operator delete(void* p) { used += p == storage ? 100 : 1000; }
int usage() { return used; }
""")
    custom_user = root / "custom_user.cpp"
    custom_user.write_text("""#include <vector>
int usage();
int main() {
    { std::vector<int> v; v.reserve(7); v.push_back(4); }
    return usage();
}
""")
    array_user = root / "array_user.cpp"
    array_user.write_text("int usage(); int main(){int* a=new int[4]; delete[] a; return usage();}")
    oversized = root / "oversized.cpp"
    oversized.write_text("""#include <inplace_vector>
struct Pair { int a, b; };
int main() { std::inplace_vector<Pair, 0x8000000000000001u> v; return sizeof(v); }
""")
    run("--check", oversized, fails=True, contains="capacity exceeds VM address space")
    large = root / "large.cpp"
    large.write_text("int main(){ int v[600] = {42}; return v[0]; }")
    run("-O0", "--run", large, fails=True, contains="stack cells, capacity is 512")
    output("42\n", "-O0", "--run", "--stack-words", 1024, large)
    fixed = root / "fixed.cpp"
    fixed.write_text("""#include <inplace_vector>
struct X { int n; X(int v):n(v){} X(const X&)=delete; X(X&&)=delete; };
int main(int mode) {
    std::inplace_vector<int, 0> empty;
    if (empty.try_push_back(1) || empty.begin() != empty.end()) return -1;
    std::inplace_vector<X, 2> v;
    v.emplace_back(3);
    X* p = v.try_emplace_back(7);
    if (v.try_emplace_back(9)) return -2;
    if (mode == 1) v.emplace_back(10);
    if (mode == 2) return v.at(2).n;
    return p->n + 10*v.capacity();
}
""")
    growth = root / "growth.cpp"
    growth.write_text("""#include <vector>
#include <new>
int main(int mode) {
    unsigned space = __adv_heap::available();
    {
        std::vector<int> v;
        if (mode == 1) v.reserve(~0u);
        if (mode == 2) v.reserve(space + 1);
        unsigned capacities[] = {1,2,3,5,5,8,8,8,12};
        for (unsigned i=0; i<9; ++i) {
            v.push_back(i);
            if (v.capacity() != capacities[i]) return -1;
        }
        std::vector<bool> flags;
        flags.push_back(true);
        bool* p = flags.data();
        if (!*p) return -2;
    }
    return __adv_heap::available() == space;
}
""")
    pool = root / "pool.cpp"
    pool.write_text("#include <new>\nint main(){ return *new int(8); }\n")
    tables = root / "tables.cpp"
    tables.write_text("""#include <type_traits>
constexpr int data[2048] = {9,3};
static_assert(std::is_same_v<std::remove_const_t<const int>, int>);
static_assert(data[0] == 9);
int main(){return sizeof(data)/sizeof(int);}
""")
    empty = root / "empty.cpp"
    empty.write_text("#include <optional>\nint main(){std::optional<int> x; return x.value();}")
    failed = root / "failed.cpp"
    failed.write_text("""#include <expected>
int decide(int n) {
    if (n) {
        std::expected<void, int> s(std::unexpect, 3);
        s.value();
        return 0;
    }
    std::expected<int, int> x(std::unexpect, 8);
    return x.value();
}
""")
    subrange = Path(__file__).resolve().parent / "corpus" / "views" / "subrange_owner.cpp"
    for case in (1, 2):
        run("--check", f"-DREJECT_CASE={case}", subrange, fails=True, contains="too many arguments")
    owner = Path(__file__).resolve().parent / "corpus" / "views" / "ranges_owner.cpp"
    for case in range(1, 7):
        message = "modifiable lvalue" if case == 6 else "no matching function"
        run("--check", f"-DREJECT_CASE={case}", owner, fails=True, contains=message)
    reverse = Path(__file__).resolve().parent / "corpus" / "views" / "reverse_const.cpp"
    for case in range(1, 5):
        message = "no converting constructor" if case == 2 else "modifiable lvalue"
        run("--check", f"-DREJECT_CASE={case}", reverse, fails=True, contains=message)
    modern = Path(__file__).resolve().parent / "corpus" / "modern"
    # Identity projections, common sentinels and dangling results discard
    # different parameters and locals in if constexpr branches.
    for family in ("borrow", "bounds", "heap_edges", "lifetime", "partition_edges",
                   "selection_edges", "truth"):
        run("--check", "-Wall", "-Werror", modern / f"ranges_{family}.cpp")
    ranges = modern / "ranges_lifetime.cpp"
    for case, message in enumerate((
        "std::ranges::dangling", "no matching function", "std::ranges::dangling", "modifiable lvalue",
    ), 1):
        run("--check", f"-DREJECT_CASE={case}", ranges, fails=True, contains=message)
    bounds = Path(__file__).resolve().parent / "corpus" / "tuple" / "bounds.cpp"
    for cases, message in (
        ((1, 2, 3, 4, 8), "index out of range"),
        ((5, 6), "requires exactly one"),
        ((7,), "modifiable lvalue"),
    ):
        for case in cases:
            run("--check", f"-DREJECT_CASE={case}", bounds, fails=True, contains=message)
    span = Path(__file__).resolve().parent / "corpus" / "views" / "span_constraints.cpp"
    for case in range(1, 8):
        message = "explicit constructor" if case <= 2 else "no matching"
        run("--check", f"-DREJECT_CASE={case}", span, fails=True, contains=message)
    narrow = Path(__file__).resolve().parent / "corpus" / "narrowing" / "reject.cpp"
    for case in range(1, 31):
        run("--check", f"-DREJECT_CASE={case}", narrow, fails=True, contains="narrowing conversion")
    literals = Path(__file__).resolve().parent / "corpus" / "user_literals" / "signatures.cpp"
    for cases, expected in (
        ((1, 2, 3), "invalid literal operator parameters"),
        ((4, 20, 31), "raw literal operator conflicts"),
        ((5, 21, 22, 23), "literal operator template requires"),
        ((6, 24), "namespace-scope functions"),
        ((7,), "default arguments"),
        ((8,), "must begin with"),
        ((9, 10, 11, 12, 15, 27, 28), "no matching literal operator"),
        ((13,), "cannot combine built-in"),
        ((14,), "conflicting string literal suffixes"),
        ((16,), "static_assert expects"),
        ((17,), "empty ordinary string"),
        ((18,), "literal operator must be a function"),
        ((19,), "attribute message string"),
        ((25, 30), "invalid 64-bit integer literal"),
        ((26, 32), "invalid double literal"),
        ((29,), "parameter pack size limit exceeded"),
    ):
        for case in cases:
            run("--check", f"-DREJECT_CASE={case}", literals, fails=True, contains=expected)
    bit_types = Path(__file__).resolve().parent / "corpus" / "bit" / "types.cpp"
    for case in range(1, 11):
        run("--check", f"-DREJECT_CASE={case}", bit_types, fails=True,
            contains="bit_cast requires a 64-bit integer or double")
    lifetime = Path(__file__).resolve().parent / "corpus" / "functional" / "lifetime.cpp"
    for case in range(1, 11):
        message = "modifiable lvalue" if case in (6, 7, 8) else "deleted function"
        run("--check", f"-DREJECT_CASE={case}", lifetime, fails=True, contains=message)
    utility = root / "bad_utility.cpp"
    for expression, message in (
        ("std::as_const(3)", "deleted function"),
        ("std::cmp_equal(true, 1)", "integer comparison excludes"),
        ("std::cmp_less(1, 2.5)", "integer comparison excludes"),
        ("std::in_range<char>(3)", "in_range excludes"),
    ):
        utility.write_text(f"#include <utility>\nint main(){{return {expression};}}\n")
        run("--check", utility, fails=True, contains=message)
    declval = Path(__file__).resolve().parent / "corpus" / "sfinae" / "declval.cpp"
    for case in range(1, 4):
        run("--check", f"-DREJECT_CASE={case}", declval, fails=True,
            contains="std::declval is only valid in unevaluated operands")
    lists = Path(__file__).resolve().parent / "corpus" / "initializer_list" / "list_requirements.cpp"
    for cases, message in (
        ((1, 2, 3, 5, 6, 8, 13, 14), "no matching function"),
        ((4, 7), "narrowing conversion"),
        ((9,), "no matching call"),
        ((10,), "ambiguous call"),
        ((11,), "dangling pointer"),
        ((12,), "invalid array initializer"),
    ):
        for case in cases:
            run("--check", f"-DREJECT_CASE={case}", lists, fails=True, contains=message)
    bindings = Path(__file__).resolve().parent / "corpus" / "tuple" / "custom_requirements.cpp"
    for case, message in enumerate((
        "inaccessible tuple member get", "use of deleted function", "no matching call",
        "reference discards const", "no matching get for tuple binding", "missing tuple_element::type",
        "inaccessible tuple_element::type", "tuple binding count mismatch",
        "cannot bind const rvalue reference to lvalue",
    ), 1):
        run("--check", f"-DREJECT_CASE={case}", bindings, fails=True, contains=message)
    trap = root / "trap.cpp"
    trap.write_text("int decide(int n){ if(n) __adv_trap(n+2); return 9; }")
    assertion = root / "assertion.cpp"
    assertion.write_text("#include <cassert>\nint decide(int n){\n assert(n);\n return 3;\n}\n")
    erased = Path(__file__).resolve().parent / "targets" / "erased_failure.cpp"
    container_bounds = erased.parent / "container_bounds.cpp"
    identity = erased.parent / "erased_identity"
    bits = Path(__file__).resolve().parent / "corpus" / "bitset" / "bounds.cpp"
    variant = Path(__file__).resolve().parent / "corpus" / "variant" / "bounds.cpp"
    for case, message in enumerate((
        "requires exactly one", "variant index out of range", "requires exactly one",
        "inconsistent deduced return types", "variant does not accept references",
        "inconsistent deduced return types", "no matching conversion",
        "invoke_r requires a compatible reference result", "invoke_r requires a compatible reference result",
        "expression does not produce a value", "no matching call", "no matching conversion",
        "invoke_r requires a compatible reference result",
        "no matching conversion", "no matching call", "no matching call",
        "inaccessible base class", "no matching function", "ambiguous base class",
        "no matching call", "no matching function",
    ), 1):
        run("--check", f"-DREJECT_CASE={case}", variant, fails=True, contains=message)
    optional = Path(__file__).resolve().parent / "corpus" / "optional" / "list_inputs.cpp"
    for case, message in enumerate(("no matching function", "no matching function", "no matching call"), 1):
        run("--check", f"-DREJECT_CASE={case}", optional, fails=True, contains=message)
    results = Path(__file__).resolve().parent / "corpus" / "expected" / "requirements.cpp"
    for case, message in enumerate((
        "and_then must return an optional", "or_else must return the same optional type",
        "same error type", "same value type",
    ), 1):
        run("--check", f"-DREJECT_CASE={case}", results, fails=True, contains=message)
    file = root / "test.advm"
    for opt in ["-O0", "-O1", "-O2"]:
        run(opt, "--run", "--arg", 0, assertion, fails=True, contains="(trap) code 3")
        output("3\n", opt, "--run", "--arg", 0, "-DNDEBUG", assertion)
        output("42\n", opt, "--run", identity / "consumer.cpp", identity / "producer.cpp", "-lnew")
        run(opt, "--entry", "inspect", "-o", file, erased, "-lnew")
        output("42\n", "--run", "--arg", 0, file)
        for mode, code in ((1, 12), (2, 12), (3, 12), (4, 14), (5, 14), (6, 14), (7, 14)):
            run("--run", "--arg", mode, file, fails=True, contains=f"(trap) code {code}")
        run(opt, "--entry", "inspect", "-o", file, container_bounds, "-lnew")
        output("42\n", "--run", "--arg", 0, file)
        for mode in range(1, 12):
            code = 9 if mode <= 9 else 2
            run("--run", "--arg", mode, file, fails=True, contains=f"(trap) code {code}")
        run(opt, "--entry", "checked_value", "-o", file, results)
        for mode, code in ((1, 3), (2, 4), (3, 4)):
            run("--run", "--arg", mode, file, fails=True, contains=f"(trap) code {code}")
        run(opt, "--entry", "empty", "-o", file, lists)
        for mode in (1, 2, 3):
            run("--run", "--arg", mode, file, fails=True, contains="(trap) code 8")
        run(opt, "--entry", "inspect", "-o", file, variant)
        for mode in (1, 2):
            run("--run", "--arg", mode, file, fails=True, contains="(trap) code 7")
        run(opt, "--entry", "inspect", "-o", file, bits)
        for mode in range(6):
            pos = (1 << 64) - 1 if mode == 4 else 65
            run("--run", "--arg", mode, "--arg", pos, file, fails=True, contains="(trap) code 5")
        run("--run", "--arg", 6, "--arg", 0, file, fails=True, contains="(trap) code 5")
        run("--run", "--arg", 7, "--arg", 64, file, fails=True, contains="(trap) code 6")
        for branch in (0, 1):
            run(opt, "--run", "--arg", branch, failed, fails=True, contains="(trap) code 4")
        run(opt, "--run", empty, fails=True, contains="(trap) code 3")
        run(opt, "--run", "--arg", 1, trap, fails=True, contains="(trap) code 3")
        output("9\n", opt, "--run", "--arg", 0, trap)
        output("107\n", opt, "--run", custom_user, custom)
        output("107\n", opt, "--run", custom_user, custom, "-lnew")
        output("105\n", opt, "--run", array_user, custom, "-lnew")
        run(opt, "--check", array_user, custom, fails=True, contains="undefined reference")
        output("27\n", opt, "--run", "--arg", 0, fixed)
        output("1\n", opt, "--run", "--arg", 0, growth, "-lnew")
        for mode in (1, 2):
            run(opt, "--run", "--arg", mode, fixed, fails=True, contains=f"(trap) code {2 if mode == 1 else 9}")
            run(opt, "--run", "--arg", mode, growth, "-lnew", fails=True, contains="(trap) code 2")
        # Placement construction is independent of the optional script heap.
        run(opt, "--run", "--stats", placement, contains=", globals 0\n")
        run(opt, "--run", "--stats", tables, contains=", globals 0\n")
        output("1\n", opt, "--run", "--entry", "raw", exhausted)
        run(opt, "--run", exhausted, fails=True, contains="(trap) code 2")
        run(opt, "--check", pool, fails=True, contains="undefined reference")
        output("8\n", opt, "--run", "--words", 512, "--stack-words", 256, "-o", file, pool, "-lnew")
        output("8\n", "--run", "--words", 325, file)
        run("--run", "--words", 324, file, fails=True, contains="(trap) code 2")
        run("--run", "--words", 322, file, fails=True, contains="(trap) code 2")
        run(opt, "--run", "--stats", pool, "-lnew", contains=", globals 2\n")
        run(opt, "--run", "--stats", "-DADVCC_HEAP_CELLS=3", pool, contains=", globals 3\n")
        run(opt, "--run", "-DADVCC_HEAP_CELLS=2", pool, fails=True, contains="(trap) code 2")
        output("100\n97\n94\n", "-Iheaders", opt, "--run", "--repeat", 3, "--arg", -3, "-o", file, source)
        output("105\n", "--run", "--arg", 2, file)
        # The first object is persistent. Five elements, the count cell and
        # block header exactly consume the remainder. Every decision frees it.
        output("18\n37\n57\n", opt, "--run", "--repeat", 3, "--arg", 5, heap)
        for count in (1, 6, -1, 1 << 62):
            run(opt, "--run", "--arg", count, heap, fails=True, contains="(trap) code 2")
        rows = Path(__file__).resolve().parent / "corpus" / "allocation" / "flat_rows.cpp"
        output("5\n", opt, "--run", "--entry", "score", "--arg", 3, rows, "-lnew")
        run(opt, "--run", "--entry", "score", "--arg", 2, rows, "-lnew", fails=True, contains="(trap) code 2")
        output("-17\n", "-I", inc, "--run", "--entry", "main", source)
        output("1.375\n", "-I", inc, "--run", "--entry", "identity", "--arg", 1.375, source)
        output("0\n", "-I", inc, "--run", "--entry", "add", "--arg", "0xffffffffffffffff",
               "--arg", "1", source)
    if "101" not in run("-I", inc, "-E", source):
        raise RuntimeError("preprocessing failed")
    scripts = root / "脚本 folder"
    scripts.mkdir()
    (scripts / "配置.hpp").write_text("#define BASE 12\n")
    macros = scripts / "宏.cpp"
    macros.write_text("""#include "配置.hpp"
#if !defined(ENABLED) || defined(OLD) || !__has_include(<local.hpp>)
#error missing options
#endif
#include <local.hpp>
int main() { EMPTY return SEED + BASE + ENABLED + VALUE + LINE; }
""", encoding="utf-8-sig")
    flags = ["-DENABLED", "-DOLD=2", "-U", "OLD", "-D", "EMPTY=", "-DVALUE=3",
             "-DVALUE=4", "-UVALUE", "-DVALUE=8", "-DLINE=__LINE__", "-I", inc]
    output("int main ( ) { return 101 + 12 + 1 + 8 + 6 ; }\n", "-E", *flags, macros)
    output("128\n", "--run", *flags, macros)
    output("124\n", "--run", *flags, "-DVALUE=4", macros)
    macros.write_text("#line 90 \"generated\"\n#include \"配置.hpp\"\n#error bad\n", encoding="utf-8")
    for action in ("-E", "--check"):
        run(action, *flags, macros, fails=True, contains="generated:91:")
    macros.write_text("#include <cstddef>\nint main() { return VALUE; }\n")
    (inc / "cstddef").write_text("#pragma once\n")
    for flag in ("-nostdinc", "-nostdinc++"):
        run(flag, "-E", macros, fails=True, contains="cannot resolve header")
        run(flag, macros, fails=True, contains="cannot resolve header")
        output("16\n", "--run", flag, "-Iheaders", "-DVALUE=(3 + 1) * 4", macros)
    for flag in ("-D", "-U", "-D=5", "-D1BAD", "-DNO-WAY", "-UX=3", "-DNAME=1\n#undef X", "-DX=\\"):
        run(source, flag, fails=True)
    run("-D__LINE__=1", source, fails=True, contains="<command line>:")
    for flag in ("-DNAME", "-UOLD", "-nostdinc++"):
        run(flag, file, fails=True, contains="requires C++ source")
    relocated(exe, root)
    if "entry f" not in run("-I", inc, "--emit-ir", source):
        raise RuntimeError("missing IR")
    if "RET" not in run("-S", file):
        raise RuntimeError("missing disassembly")
    run("--run", "--arg", 5, "--stats", file, contains="decision cost")
    # A fill pass before full unrolling lowers its static size threshold,
    # leaving two loops in packed.cpp and tripling the execution budget.
    packed = Path(__file__).resolve().parent / "corpus" / "local_loops" / "packed.cpp"
    run("-O2", "--entry", "strategy", "--arg", 123, "--arg", 456, "--run", "--budget", 40, packed)
    run("--run", "--arg", 1, "--init-budget", 0, file, fails=True, contains="initialization failed")
    run("--run", "--arg", 1, "--init-budget", 1000, "--budget", 0, file, fails=True, contains="decision failed")
    run("--run", file, fails=True, contains="1 entry arguments")
    run("--run", "--arg", "1e9999", file, fails=True)
    run("--run", "--entry", "identity", "--arg", "1e9999", "-I", inc, source, fails=True)
    run("--max-instructions", 1, file, fails=True)
    run("--words", 1, file, fails=True)
    run("--check", file)
    run("--run", "--repeat", 0, file, fails=True)
    run("--other", source, fails=True)
    run("--budget", "4294967296", source, fails=True, contains="invalid number")
    run("--run", "-S", file, fails=True)
    run("--entry", "main", file, fails=True)
    run("-I", inc, source, "-o", source, fails=True)

    # Separate translation units with private state and shared callbacks.
    callbacks = sorted((Path(__file__).resolve().parent / "targets/callbacks").glob("*.cpp"))
    for level in range(3):
        image = root / "callbacks.advm"
        flags = ["--run", "--arg", 5, "--repeat", 3]
        expected = "100812\n141016\n181220\n"
        output(expected, *flags, f"-O{level}", *callbacks, "-o", image)
        output(expected, *flags, image)

    lineup = sorted((Path(__file__).resolve().parents[1] / "examples/lineup").glob("*.cpp"))
    # Independent oracle: sort slots by team priority, then choose the
    # first caster, the first attacker or wait. No compaction on holes.
    def decisions(mask: int) -> str:
        available = [slot for slot in (1, 4, 2, 0, 3) if mask & (1 << slot)]
        result = []
        for turn in range(1, 9):
            ready = {slot: (slot + turn) % 4 for slot in available}
            casts = [10 * (slot + 1) + 2 for slot, phase in ready.items() if phase == 0]
            attacks = [10 * (slot + 1) + 1 for slot, phase in ready.items() if phase >= 2]
            result.append(str((casts or attacks or [0])[0]))
        return "\n".join(result) + "\n"

    for level in range(3):
        image = root / f"lineup-{level}.advm"
        output(decisions(31), "--run", "--arg", 31, "--repeat", 8, f"-O{level}", *lineup, "-o", image)
        for mask in range(32):
            output(decisions(mask), "--run", "--arg", mask, "--repeat", 8, image)

    team = root / "多人 团队"
    shutil.copytree(Path(__file__).resolve().parents[1] / "examples/team", team)
    policy = team / "同一 策略.cpp"
    (team / "policy.cpp").rename(policy)
    inputs = [team / "arbiter.cpp", policy, team / "board.cpp"]
    combined = team / "result.advm"
    for opt in ("-O0", "-O1", "-O2"):
        for n in (0, 5, 9):
            flags = ["--run", "--arg", n, "--repeat", 8]
            direct = run(*flags, opt, team / "direct.cpp")
            output(direct, *flags, opt, *inputs, "-o", combined)
            output(direct, *flags, combined)
    run("-E", *inputs, fails=True, contains="single source")
    run("--entry", "x", *inputs, fails=True, contains="no entry")
    code = policy.read_text(encoding="utf-8")
    policy.write_text(code.replace("++turns;", "int unused; ++turns;"), encoding="utf-8")
    run("-Wall", "-Werror", *inputs, fails=True, contains="[-Wunused-variable]")
    policy.write_text(code, encoding="utf-8")
    prior = combined.read_bytes()
    act, skill = team / "act.cpp", team / "skill.cpp"
    act.write_text("enum class Act {wait, cast}; Act offer(); int decide(){return offer()==Act::cast ? 42 : 0;}")
    skill.write_text("enum class Act {wait, cast=2}; Act offer(){return Act::cast;}")
    run(act, skill, "-o", combined, fails=True, contains="incompatible definition")
    if combined.read_bytes() != prior:
        raise RuntimeError("incompatible translation unit replaced the previous image")
    skill.write_text("enum class Act {wait, cast=1}; Act offer(){return Act::cast;}")
    output("42\n", "--run", act, skill, "-o", combined)
    output("42\n", "--run", combined)

    # Never clobber a non-image file, even if it has an image extension.
    not_image = root / "bad.advm"
    not_image.write_text("not an image")
    run("-I", inc, source, "-o", not_image, fails=True)
    if not_image.read_text() != "not an image":
        raise RuntimeError("source was overwritten")
    not_image.write_bytes(file.read_bytes()[:-1])
    run("--check", not_image, fails=True)

    # Failed builds must leave previous images intact.
    prior = file.read_bytes()
    source.write_text("int main() {\n    return ;/\n}\n")
    proc = subprocess.run([str(exe), "-o", str(file), str(source)], cwd=root,
                          capture_output=True, text=True, timeout=15)
    if not proc.returncode or not re.search(r"test\.cpp:2:\d+:", proc.stderr) or file.read_bytes() != prior:
        raise RuntimeError(f"failure handling or source location is wrong: {proc.stderr}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--advcc", type=Path, required=True)
    options = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="advcc-cli-") as tmp:
        tests(options.advcc.resolve(), Path(tmp))
