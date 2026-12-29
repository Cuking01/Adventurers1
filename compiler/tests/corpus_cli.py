"""Exercise fail-fast and exhaustive advcc_corpus batches in a temporary tree."""

from pathlib import Path
import subprocess
import sys
import tempfile


def check(binary: Path, directory: Path) -> None:
    def run(*args, status=0):
        result = subprocess.run([binary, "cases.txt", *args], cwd=directory, text=True,
                                capture_output=True, timeout=30)
        assert result.returncode == status, (args, result.returncode, result.stdout, result.stderr)
        return result

    def program(name, text):
        (directory / name).write_text(text, encoding="utf-8")

    program("state.cpp", "int n; int decide() { return ++n; }")
    program("bad.hpp", "int decide() { return missing; }")
    program("first.cpp", '#include "bad.hpp"\n')
    program("fault.cpp", "int decide() { __adv_trap(42); return 0; }")
    program("last.cpp", "int decide() { return 42; }")
    program("cases.txt", "0 0 first.cpp\n0 0 state.cpp\n0 0 fault.cpp\n0 0 last.cpp\n")
    first = run(status=1)
    assert "first.cpp: " in first.stderr and "bad.hpp:1:" in first.stderr, first.stderr
    assert not first.stdout and "fault.cpp" not in first.stderr, first

    batch = run("--keep-going", "--repeat", "2", "--artifacts", "images", status=1)
    assert "first.cpp: " in batch.stderr and "fault.cpp: -O0: decision 0 fault" in batch.stderr, batch
    assert "2 of 4 fixtures failed" in batch.stderr, batch
    assert [int(row.split()[0]) for row in batch.stdout.splitlines()] == [1, 2] * 3 + [42] * 6, batch
    images = directory / "images"
    for suffix in (".o", ".0.advm", ".1.advm", ".2.advm"):
        assert not (images / ("0" + suffix)).exists()
        for index in (1, 3):
            assert (images / (str(index) + suffix)).stat().st_size

    program("cases.txt", "0 0 state.cpp\n0 0 last.cpp\n")
    baseline = run("--repeat", "3")
    success = run("--repeat", "3", "--keep-going")
    assert success.stdout == baseline.stdout and not success.stderr
    for options in (("--keep-going", "--keep-going"), ("--repeat",), ("--repeat", "0"),
                    ("--repeat", "-1"), ("--repeat", "1", "--repeat", "1"), ("--unknown",)):
        assert "usage:" in run(*options, status=1).stderr
    program("cases.txt", "malformed\n0 0 last.cpp\n")
    invalid = run("--keep-going", status=1)
    assert "invalid fixture list" in invalid.stderr and not invalid.stdout


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="advcc-corpus-") as tmp:
        check(Path(sys.argv[1]).resolve(), Path(tmp))
