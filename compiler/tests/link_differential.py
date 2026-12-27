#!/usr/bin/env python3
"""Compare trusted team fixtures across native C++17, advcc and ADVM reload."""
from __future__ import annotations

import argparse
from pathlib import Path
import shutil
import tempfile

from differential import execute


TEAM = Path(__file__).resolve().parent / "link" / "team"
LINEUP = Path(__file__).resolve().parents[1] / "examples" / "lineup"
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


def lineup_sources(root: Path) -> list[str]:
    shutil.copytree(LINEUP, root)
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
    files = []
    for slot in ("first", "second", "third", "fourth", "fifth"):
        name = f"{slot}.cpp"
        (root / name).write_text(f'#define propose {slot}\n#include "policy.cpp"\n#undef propose\n')
        files.append(name)
    files.append("arbiter.cpp")
    (root / "complete.cpp").write_text("".join(f'#include "{name}"\n' for name in files))
    return files


def native(cxx: str, root: Path, files: list[str], single: bool) -> str:
    driver = root / "main.cpp"
    sources = [str(driver)]
    if single:
        driver.write_text('#include "complete.cpp"\n' + DRIVER)
    else:
        driver.write_text(DRIVER)
        sources.extend(str(root / name) for name in files)
    program = str(root / "reference")
    execute([cxx, "-std=c++17", "-pedantic-errors", "-O2", "-fsanitize=undefined",
             "-fno-sanitize-recover=all", "-I", str(root), *sources, "-o", program], 30)
    return execute([program], 10)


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
    run = ["--run", "--repeat", "128"]
    for level in ("-O0", "-O1", "-O2"):
        for name in ("complete.cpp", f"{root.name}.advlink"):
            binary = str(root / "team.advm")
            cmd = [advcc, level, "-o", binary, *run, str(root / name)]
            label = f"{root.name} {level} {name}"
            check(label, execute(cmd, 10), reference)
            check(f"{label} ADVM", execute([advcc, *run, binary], 10), reference)
    print(f"{root.name}: 128 decisions matched for single and linked sources, O0/O1/O2 and ADVM, "
          f"native UBSan {', '.join(compilers)}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--advcc", required=True)
    parser.add_argument("--cxx", action="append")
    args = parser.parse_args()
    compilers = args.cxx or ["g++"]
    with tempfile.TemporaryDirectory() as temp:
        for name, prepare in (("team", team_sources), ("lineup", lineup_sources)):
            root = Path(temp) / name
            compare(args.advcc, compilers, root, prepare(root))


if __name__ == "__main__":
    main()
