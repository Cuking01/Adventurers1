"""Exercise the standalone tools as a user, including source and binary error paths."""
from __future__ import annotations

import argparse
from pathlib import Path
import re
import subprocess
import tempfile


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
    file = root / "test.advm"
    for opt in ["-O0", "-O1", "-O2"]:
        output("100\n97\n94\n", "-Iheaders", opt, "--run", "--repeat", 3, "--arg", -3, "-o", file, source)
        output("105\n", "--run", "--arg", 2, file)
        # The first object is persistent. Five elements, the count cell and
        # block header exactly consume the remainder. Every decision frees it.
        output("18\n37\n57\n", opt, "--run", "--repeat", 3, "--arg", 5, heap)
        for count in (1, 6, -1, 1 << 62):
            run(opt, "--run", "--arg", count, heap, fails=True, contains="(trap) code 2")
        output("-17\n", "-I", inc, "--run", "--entry", "main", source)
        output("1.375\n", "-I", inc, "--run", "--entry", "identity", "--arg", 1.375, source)
        output("0\n", "-I", inc, "--run", "--entry", "add", "--arg", "0xffffffffffffffff",
               "--arg", "1", source)
    if "101" not in run("-I", inc, "-E", source):
        raise RuntimeError("preprocessing failed")
    if "entry f" not in run("-I", inc, "--emit-ir", source):
        raise RuntimeError("missing IR")
    if "RET" not in run("-S", file):
        raise RuntimeError("missing disassembly")
    run("--run", "--arg", 5, "--stats", file, contains="decision cost")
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
