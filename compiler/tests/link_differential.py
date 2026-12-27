#!/usr/bin/env python3
"""Compare one trusted team fixture across native C++17, advcc and ADVM reload."""
from __future__ import annotations

import argparse
from pathlib import Path
import tempfile

from differential import execute


TEAM = Path(__file__).resolve().parent / "link" / "team"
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


def native(cxx: str, root: Path, single: bool) -> str:
    driver = root / "main.cpp"
    sources = [str(driver)]
    if single:
        driver.write_text('#include "complete.cpp"\n' + DRIVER)
    else:
        driver.write_text(DRIVER)
        sources.append(str(TEAM / "team.cpp"))
        for side in ("first", "second"):
            path = root / f"{side}.cpp"
            path.write_text(f'#define WORKER {side}\n#include "worker.cpp"\n')
            sources.append(str(path))
        sources.append(str(TEAM / "board.cpp"))
    program = str(root / "reference")
    execute([cxx, "-std=c++17", "-pedantic-errors", "-O2", "-fsanitize=undefined",
             "-fno-sanitize-recover=all", "-I", str(TEAM), *sources, "-o", program], 30)
    return execute([program], 10)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--advcc", required=True)
    parser.add_argument("--cxx", action="append")
    args = parser.parse_args()
    compilers = args.cxx or ["g++"]
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        reference = None
        for cxx in compilers:
            for single in (True, False):
                output = native(cxx, root, single)
                if reference is None:
                    reference = output
                check(f"{cxx} {'single' if single else 'multi'}", output, reference)
        if "0" in reference.splitlines():
            raise RuntimeError("native instance identity check failed")
        run = ["--run", "--repeat", "128"]
        for level in ("-O0", "-O1", "-O2"):
            for name in ("complete.cpp", "team.advlink"):
                binary = str(root / "team.advm")
                cmd = [args.advcc, level, "-o", binary, *run, str(TEAM / name)]
                check(f"{level} {name}", execute(cmd, 10), reference)
                check(f"{level} {name} ADVM", execute([args.advcc, *run, binary], 10), reference)
    print(f"128 decisions matched for single and linked sources, O0/O1/O2 and ADVM, native UBSan {', '.join(compilers)}")


if __name__ == "__main__":
    main()
