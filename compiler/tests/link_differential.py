#!/usr/bin/env python3
"""Compare trusted team fixtures across native C++, advcc and ADVM reload."""
from __future__ import annotations

import argparse
from pathlib import Path
import re
import shutil
import tempfile

from differential import execute, invoke


TEAM = Path(__file__).resolve().parent / "link" / "team"
EXAMPLES = Path(__file__).resolve().parents[1] / "examples"
DRIVER = r"""
#include <cstdio>
extern unsigned long long decide();
int main() {
    for (int i = 0; i < 128; ++i)
        std::printf("%llu\n", decide());
}
"""


def check(label: str, actual: str, reference: str) -> None:
    values = actual.splitlines()
    if len(values) != 128:
        raise RuntimeError(f"{label} returned {len(values)} decisions")
    for i, (result, expected) in enumerate(zip(values, reference.splitlines())):
        if result != expected:
            raise RuntimeError(f"{label} decision {i}: expected {expected}, got {result}")


def team_sources(root: Path) -> list[str]:
    shutil.copytree(TEAM, root)
    for side in ("first", "second"):
        (root / f"{side}.cpp").write_text(f'#define WORKER {side}\n#include "worker.cpp"\n')
    return ["team.cpp", "first.cpp", "second.cpp", "board.cpp"]


def combine_sources(root: Path, files: list[str]) -> list[str]:
    (root / "complete.cpp").write_text("".join(f'#include "{name}"\n' for name in files))
    return files


def template_sources(root: Path) -> list[str]:
    # Each caller sees a definition for tick and a prototype for advance.
    # Only one translation unit provides both instantiations. Its private
    # counter and the function pointer must agree across all three units.
    root.mkdir()
    (root / "policy.hpp").write_text("""\
#pragma once
using U = unsigned long long;
template<class T> T advance(T);
template<int I> U tick(U n) {
    static U step;
    return advance(n + ++step + I);
}
extern template U tick<3>(U);
U peer(U);
""")
    (root / "caller.cpp").write_text("""\
#include "policy.hpp"
constexpr auto callback = &tick<3>;
U decide() {
    static U turn;
    U x = callback(++turn);
    return peer(x) * 131 + advance(turn);
}
""")
    (root / "peer.cpp").write_text("""\
#include "policy.hpp"
U peer(U x) { return tick<3>(x); }
""")
    (root / "provider.cpp").write_text("""\
#include "policy.hpp"
template<class V> V advance(V n) { return n * 3 + 1; }
template U advance<U>(U);
template U tick<3>(U);
""")
    return combine_sources(root, ["caller.cpp", "peer.cpp", "provider.cpp"])


def lineup_sources(root: Path) -> list[str]:
    shutil.copytree(EXAMPLES / "lineup", root)
    # Rotate through all 32 masks in Gray code order. Each transition changes
    # exactly one slot, without reinitializing the inactive policy instances.
    (root / "arbiter.cpp").rename(root / "choose.cpp")
    (root / "arbiter.cpp").write_text("""\
#define decide choose
#include "choose.cpp"
#undef decide
unsigned long long decide() {
    static unsigned turn;
    unsigned k = turn++ % 32;
    return choose(k ^ (k >> 1));
}
""")
    return combine_sources(root, ["arbiter.cpp", "policy.cpp"])


def rescue_sources(root: Path) -> list[str]:
    shutil.copytree(EXAMPLES / "rescue", root)
    return combine_sources(root, ["team.cpp", "triage.cpp", "rotation.cpp"])


def salvo_sources(root: Path) -> list[str]:
    shutil.copytree(EXAMPLES / "salvo", root)
    return combine_sources(root, ["team.cpp", "choose.cpp", "replay.cpp"])


def salvo_matrix(advcc: str, root: Path) -> None:
    # Generate slots as text in the caller, borrow its buffer in observe(),
    # and use the subrange returned by choose() before destroying that buffer.
    (root / "team.cpp").write_text("""\
#include "line.hpp"
#include <string_view>
extern void observe(std::string_view, std::span<Enemy>);
extern Aim choose(std::span<const Enemy>, unsigned, unsigned);
unsigned long long decide() {
    static unsigned turn;
    unsigned code = turn++;
    unsigned width = code % 7;
    unsigned power = code / 7 % 4;
    code /= 28;
    char trace[5];
    for (auto& c : trace) {
        c = char('0' + code % 3);
        code /= 3;
    }
    Enemy line[5];
    observe(std::string_view(trace, 5), line);
    auto aim = choose(line, width, power);
    if (aim.slots.empty()) return 0;
    return 1000 * aim.slots.size() + 100 * (1 + (aim.slots.data() - line)) + aim.damage;
}
""")
    expected = []
    for code in range(3 ** 5):
        line = [(code // 3 ** slot) % 3 for slot in range(5)]
        for power in range(4):
            # Prefix sums give a separate calculation of every range score.
            prefix = [0]
            for hp in line:
                prefix.append(prefix[-1] + min(hp, power))
            for width in range(7):
                n = min(width, len(line))
                scores = [prefix[i+n] - prefix[i] for i in range(len(line) + 1 - n)]
                best = max(scores)
                value = 1000 * n + 100 * (1 + scores.index(best)) + best if best else 0
                expected.append(str(value))
    for level in ("-O0", "-O1", "-O2"):
        results = execute([advcc, level, "--run", "--repeat", str(len(expected)),
                           *(str(root / name) for name in ("team.cpp","choose.cpp","replay.cpp"))], 45).splitlines()
        if len(results) != len(expected):
            raise RuntimeError(f"salvo {level}: expected {len(expected)} results, got {len(results)}")
        for turn, (got, want) in enumerate(zip(results, expected)):
            if got != want:
                raise RuntimeError(f"salvo {level} turn {turn}: expected {want}, got {got}")
    print(f"salvo: {len(expected)} targeting cases matched at all optimization levels")


def ring_sources(root: Path) -> list[str]:
    # One static cycle with opposite directions for code and data. The
    # caller is declared first and invokes the cycle in a dynamic initializer.
    root.mkdir()
    (root / "peer.cpp").write_text("""\
extern unsigned long long next(unsigned long long);
extern unsigned long long previous[2];
unsigned long long cells[2]={3,11};
constexpr auto callback=&next;
constexpr auto remote=previous+1;
unsigned long long pulse(unsigned long long depth) {
    *remote+=++cells[0];
    auto value=depth ? callback(depth-1) : cells[0];
    return value*131+cells[1]+*remote;
}
""")
    (root / "team.cpp").write_text("""\
extern unsigned long long first(unsigned long long);
unsigned long long seed=first(3);
unsigned long long turn;
unsigned long long decide() {return seed+first(++turn%37);}
""")
    files = ["start.cpp"]
    (root / files[0]).write_text('#define first pulse0\n#include "team.cpp"\n#undef first\n')
    for i in range(5):
        after, before = (i + 1) % 5, (i - 1) % 5
        names = {"next": f"pulse{after}", "previous": f"cells{before}"}
        names.update({name: f"{name}{i}" for name in ("cells", "pulse", "callback", "remote")})
        files.append(f"p{i}.cpp")
        (root / files[-1]).write_text(
            "".join(f"#define {name} {target}\n" for name, target in names.items())
            + '#include "peer.cpp"\n' + "".join(f"#undef {name}\n" for name in names))
    return combine_sources(root, files)


def native(cxx: str, root: Path, files: list[str], single: bool) -> str:
    driver = root / "main.cpp"
    sources = [str(driver)]
    if single:
        driver.write_text('#include "complete.cpp"\n' + DRIVER)
    else:
        driver.write_text(DRIVER)
        sources.extend(str(root / name) for name in files)
    program = str(root / "reference")
    standard = "-std=c++20" if root.name in ("rescue", "salvo") else "-std=c++17"
    execute([cxx, standard, "-pedantic-errors", "-O2", "-fsanitize=undefined",
             "-fno-sanitize-recover=all", "-I", str(root), *sources, "-o", program], 30)
    return execute([program], 10)


def check_limits(command: list[str], label: str, reference: str, size: int, init: int,
                 costs: list[int]) -> None:
    # Use the measured costs so instruction improvements do not require
    # changing any fixtures. A failing decision must leave just the prefix
    # produced before the first invocation that needs the peak budget.
    peak = max(costs)
    exact = ["--max-instructions", str(size), "--init-budget", str(init), "--budget", str(peak)]
    check(f"{label} exact budgets", execute([*command, *exact], 10), reference)
    for option, value, error, prefix in (
        ("--max-instructions", size, "bad code size", 0),
        ("--init-budget", init, "initialization failed", 0),
        ("--budget", peak, "decision failed", costs.index(peak)),
    ):
        if option == "--init-budget" and value == 0:
            continue  # A static-only image already ran with the smallest valid budget.
        result = invoke([*command, option, str(value - 1)], 10)
        if not result.returncode or error not in result.stderr or (
                result.stdout.splitlines() != reference.splitlines()[:prefix]):
            raise RuntimeError(f"{label} wrong failure at {option} {value - 1}\n{result.stderr}")


def reload_image(command: list[str], label: str, reference: str, limits: bool) -> None:
    # Measure the saved image, without counting compilation or optimization.
    result = invoke([*command, "--stats"], 10)
    if result.returncode:
        raise RuntimeError(f"{label} ADVM failed\n{result.stderr}")
    check(f"{label} ADVM", result.stdout, reference)
    size = re.search(r"^instructions (\d+), functions (\d+), globals (\d+)", result.stderr, re.M)
    init = re.search(r"^initialization cost (\d+)/", result.stderr, re.M)
    costs = [int(v) for v in re.findall(r"^decision cost (\d+)/", result.stderr, re.M)]
    if not size or not init or len(costs) != len(reference.splitlines()):
        raise RuntimeError(f"{label} incomplete statistics\n{result.stderr}")
    if limits:
        check_limits(command, label, reference, int(size[1]), int(init[1]), costs)
    print(f"{label}: instructions={size[1]} functions={size[2]} globals={size[3]} "
          f"init={init[1]} total={sum(costs)} peak={max(costs)}")


def compare(advcc: str, compilers: list[str], root: Path, files: list[str]) -> None:
    reference = None
    for cxx in compilers:
        for single in (True, False):
            output = native(cxx, root, files, single)
            if reference is None:
                reference = output
            check(f"{root.name} {cxx} {'single' if single else 'multi'}", output, reference)
    if root.name == "team" and "0" in reference.splitlines():
        raise RuntimeError("native instance identity check failed")
    if root.name == "rescue":
        # Six observations repeat, but the next medic changes on the second pass.
        cycle = (140, 0, 314, 0, 132, 242, 340, 0, 114, 0, 232, 342)
        expected = "\n".join(str(cycle[i % len(cycle)]) for i in range(128))
        check("rescue trace", reference, expected)
    if root.name == "salvo":
        # In 03005 the live units are four slots apart counting both ends.
        # A width-three salvo cannot hit both. Tied damage prefers the left.
        cycle = (107, 308, 0, 304, 112, 104)
        expected = "\n".join(str(cycle[i % len(cycle)]) for i in range(128))
        check("salvo trace", reference, expected)
    run = ["--run", "--repeat", "128"]
    obj = []
    for file in files:
        obj.append(str((root / file).with_suffix(".o")))
        execute([advcc, "-c", str(root / file), "-o", obj[-1]], 10)
    for level in ("-O0", "-O1", "-O2"):
        for name, sources in (("single", [str(root / "complete.cpp")]),
                              ("multi", [str(root / file) for file in files]), ("objects", obj)):
            binary = str(root / f"{name}{level}.advm")
            stack = ["--stack-words", "2048"] if root.name == "ring" else []
            cmd = [advcc, level, *stack, "-o", binary, *run, *sources]
            label = f"{root.name} {level} {name}"
            check(label, execute(cmd, 10), reference)
            reload_image([advcc, *run, binary], label, reference,
                         limits=name == "multi" and root.name in ("ring", "rescue"))
            if name == "objects" and Path(binary).read_bytes() != (root / f"multi{level}.advm").read_bytes():
                raise RuntimeError(f"{label} differs from a direct source link")
    print(f"{root.name}: 128 decisions matched for single and linked sources, O0/O1/O2 and ADVM, "
          f"native UBSan {', '.join(compilers)}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--advcc", required=True)
    parser.add_argument("--cxx", action="append")
    args = parser.parse_args()
    compilers = args.cxx or ["g++"]
    with tempfile.TemporaryDirectory() as temp:
        for name, prepare in (("team", team_sources), ("lineup", lineup_sources),
                              ("ring", ring_sources), ("rescue", rescue_sources),
                              ("templates", template_sources), ("salvo", salvo_sources)):
            root = Path(temp) / name
            compare(args.advcc, compilers, root, prepare(root))
            if name == "salvo":
                salvo_matrix(args.advcc, root)


if __name__ == "__main__":
    main()
