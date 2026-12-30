#!/usr/bin/env python3
"""Check unmodified C++17 declarations and diagnostics from GCC 14.2.0.

These are compile-only tests. Some intentionally have no entry point, use
undefined functions, or contain code that must never be executed.
"""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import re
import runpy
import subprocess
import sys
import tempfile

from gcc_cases import SOURCE_DIR, checked_bytes

ROOT = Path(__file__).resolve().parents[2]
SOURCES = {
    "cpp1z/aggr-base2.C": "13349b229056c3e2f684468fbebbb23b15247518c699d2c4d51591eb5c1af011",
    "cpp1z/aggr-base3.C": "8ef059547c5011076b46d600884570a9679658ca2651941f1ac252fd343692eb",
    "cpp1z/aggr-base7.C": "aa4c29a508d80629d5cc4e7a0ccd344fa9dc34a4ed8c0460f667494741e30ca0",
    "cpp1z/aggr-base8.C": "dc736749ff2962c7e1a58972014e50435573c6bba35dacf208f7aaedfa065227",
    "cpp1z/aggr-base9.C": "6f6dbad933e4236f301a287d15bd121a17730ff84d38c8d52def29ef40c98e2e",
    "cpp1z/constexpr-if1.C": "d361790fd12f9477b0ca53d8c4a364f4f976b324763d6e0dc6f00112d5ba4f38",
    "cpp1z/constexpr-if14.C": "941626e694b8d002a4c47051dce0c7fde305bbc7b3143d94acd8481a9efccfd2",
    "cpp1z/constexpr-if28.C": "e0368a6d9ce9f81b7166ef0d4c85a5b10de4038ed39a1088b275129064061afb",
    "cpp1z/constexpr-if30.C": "bf7224f20e466499c98aa80597246a3948258fedffdb230c1c73e4ceb247cfef",
    "cpp1z/constexpr-if4.C": "bf95bd1614e2b029f3d1eff40bc0b972bfb95e6a12e3197f15976f2ef2388b59",
    "cpp1z/constexpr-if8.C": "ec3702c6334f792e24baf7ed2476c8ca287c98a3ef567188d9a3268627257bfa",
    "cpp1z/constexpr-lambda1.C": "966c08d264f38917cafa1f6818b6793f571392238bce732f98f6eaa4adbef7fd",
    "cpp1z/constexpr-lambda13.C": "2077f2a7fece91c1dfd418d4929c722655c1f6b3bd99949ac4063b4365d2e322",
    "cpp1z/constexpr-lambda17.C": "5cdbf7d229288dbeaca048fadd3f83d4140a7e8c2cf8126e5c053ba930343d8e",
    "cpp1z/constexpr-lambda20.C": "7abb71b3accf03090277c569ceec29c402c36d2a1eb893fc817c1c5c426bab72",
    "cpp1z/constexpr-lambda5.C": "d9f03719380616c44c479bffafc856b76920f5fce4f76c29f964f48461a29e77",
    "cpp1z/constexpr-lambda7.C": "ee04b9d88cfbdc19cb8a6f92bc8fa48e508ac53cb64115cb4645f3c49c9fb7a2",
    "cpp1z/constexpr-lambda8.C": "d3b2e50e7a133f3d99aa576cdc2720bd1fbd6d5590e70998cb3f2aeb0913c95d",
    "cpp1z/decomp11.C": "a09bcac695ef7aa1fba5f9b4cec75305a1bc74e8f2e060c4075e7916745832a2",
    "cpp1z/decomp13.C": "6dae2d16aa6c774f90a636465246b3b5044dd3a71f65b6ce904958ca3384fa77",
    "cpp1z/decomp16.C": "81d29c15b51971f54cf72f40c32328f7d9dd1aeebe6328fee2d278bb3bb8a64f",
    "cpp1z/decomp23.C": "490b73bf5c264f350346b6c87942eeee28041514d9d8564ecf4d32614112f682",
    "cpp1z/decomp26.C": "7ac3480ba88f987bee3303f9100f54a14e9abc06226da2379ef3417619c43e23",
    "cpp1z/decomp40.C": "cd0d369a8ad70b7762d8bfd0141a65909e4da052c31e7e83e8de2f6dd5e8a822",
    "cpp1z/decomp58.C": "abe60d185e014062f726af91309d4de65c7e19af4ddae565394fce7abb187d9c",
    "cpp1z/elide5.C": "e874b91f83a7572752f05a2538520612cdbd2de3e00d36229a9d0da1f7ad8752",
    "cpp1z/elide6.C": "6cc99a85da35cc12dfec726637cb54e3ceacf0a683872ff00c67d128f1939983",
    "cpp1z/elide7.C": "134edba69481b90c4343b80d545e142ed0c728c6fd7597e2a83556fc15623fd4",
    "cpp1z/fold12.C": "20d488f503f2da4785505d20ed13727bb878b29b52161aaf0684bce8c4efd4a9",
    "cpp1z/fold2.C": "d3701766f0db03e8df273933d7b84e286f8760fd4f760562976693b390504b4f",
    "cpp1z/fold4.C": "c7470e61f1af5158e1706fccd353d66dffe0ce72f5365f5bc37a28339d7e2c20",
    "cpp1z/fold3.C": "0985897bb184755cb02e783330f4145f53bbe63f56ac34a8247a3957236c8357",
    "cpp1z/fold5.C": "1de0badff5f11969d5b1d1118264389934f4734664e00917aa1e94f34913ff89",
    "cpp1z/fold7.C": "ce6b19acee5b26dc1a2a6504b93e0ec448173610edc3f161868205cf85e7fdcd",
    "cpp1z/fold8.C": "06d60075be87fc523707ea8b1bacb7a487d35e165bb270ef6be1abc84e958104",
    "cpp1z/fold9.C": "08865b6c756c0caf4139713d5be402e62714329290230c4da094c629b82cf620",
    "cpp1z/lambda-this1.C": "8e259741cab64500c387e49e15aa78406e652945ffc4596afb696cd596cdcd54",
    "cpp1z/lambda-this3.C": "b05b8d0b8dac0a993547bddf24d82f116884910b2ea1f8882786524b553b139c",
    "cpp1z/lambda-this4.C": "d12d8ca03dd48c27de4849b46aa60bc53c11fc01ea87cc1597d643dfe568cd47",
    "cpp1z/lambda-this6.C": "01ec2c3287b8cf6064d5665cc3b47953af9c3701c6d7ce3f9ebb641da331f6e4",
    "cpp1z/lambda-this7.C": "f10fea160a07c1c67eb4aca0f5219ced4c198ac35b8513a28b9b773125017679",
}

# Locations of the first native error (GCC/Clang may choose different
# sides of a jump), advcc location, and a required fragment of its reason.
# Never count a crash or an earlier, unrelated syntax error as a rejection.
ERRORS = {
    "cpp1z/aggr-base2.C": ((11,), 11, "inaccessible function"),
    "cpp1z/aggr-base3.C": ((9,), 9, "no converting constructor"),
    "cpp1z/constexpr-if30.C": ((5,), 3, "before deduction"),
    "cpp1z/constexpr-if4.C": ((6, 9), 6, "jump to label"),
    "cpp1z/constexpr-if8.C": ((8, 12), 12, "jump to label"),
    "cpp1z/constexpr-lambda13.C": ((3,), 3, "repeated constexpr"),
    "cpp1z/constexpr-lambda7.C": ((11,), 11, "requires a constexpr definition"),
    "cpp1z/constexpr-lambda8.C": ((10, 13), 10, "expected an automatic variable"),
    "cpp1z/decomp16.C": ((10,), 10, "invalid condition declaration"),
    "cpp1z/decomp26.C": ((6,), 6, "expected an array or record for structured binding"),
    "cpp1z/elide7.C": ((14,), 14, "deleted function"),
    "cpp1z/fold3.C": ((10, 12), 12, "empty unary fold has no identity"),
    "cpp1z/fold12.C": ((7,), 7, "missing fold operand"),
    "cpp1z/lambda-this1.C": ((8,), 8, "duplicate lambda capture"),
}


def check(name: str, code: int, log: str, *, native: bool, source: str) -> None:
    if name not in ERRORS:
        if code == 0:
            return
        expected = "successful compilation"
    else:
        lines, line, reason = ERRORS[name]
        if native:
            first = next((s for s in log.splitlines() if re.search(r": (?:fatal )?error:", s)), "")
            match = re.search(r"(?:^|[/\\])" + re.escape(source) + r":(\d+):\d+: error:", first)
            if code == 1 and match and int(match[1]) in lines:
                return
            expected = f"error on one of lines {lines}"
        else:
            first = log.lstrip().partition("\n")[0]
            match = re.search(r"(?:^|[/\\])" + re.escape(source) + r":(\d+):\d+: (.+)", first)
            if code == 1 and match and int(match[1]) == line and reason in match[2]:
                return
            expected = f"line {line}, {reason}"
    raise RuntimeError(f"expected {expected}, got status {code}\n{log[:2000]}")


def host(name: str, path: Path, compiler: str, *, native: bool) -> None:
    obj = path.parent.parent / "case.o"
    obj.unlink(missing_ok=True)
    flags = (["-std=c++17", "-fsyntax-only", "-pedantic-errors", "-fdiagnostics-color=never"]
             if native else ["-nostdinc++", "-I" + str(ROOT / "compiler/stdlib"), "-c", "-o", str(obj)])
    proc = subprocess.run([compiler, *flags, path], env={**os.environ, "LC_ALL": "C"},
                          text=True, errors="replace", capture_output=True, timeout=120)
    check(name, proc.returncode, proc.stderr, native=native, source=path.name)
    if not native and not proc.returncode and not obj.stat().st_size:
        raise RuntimeError("empty object")


def device(build: Path, paths: dict[str, Path], folder: Path) -> int:
    # Return all diagnostic text in one transfer, including expected errors.
    targets = runpy.run_path(str(ROOT / "tools/test-advcc-targets.py"))
    script = folder / "check.sh"
    with script.open("w", encoding="utf-8") as out:
        print("set -eu", file=out)
        for i, src in enumerate(paths.values()):
            print("code=0", file=out)
            print(f"timeout 30 ./advcc -nostdinc++ -Istdlib -c inputs/{src.name} "
                  f"-o {i}.o >log 2>&1 || code=$?", file=out)
            print(f'if [ "$code" -eq 0 ] && [ ! -s {i}.o ]; then code=120; fi', file=out)
            print(f'echo ADVCC_RESULT {i} "$code"; cat log; echo', file=out)
        print("echo ADVCC_END", file=out)
    payload = [script, folder / "inputs", ROOT / "compiler/stdlib"]
    with targets["android"](build, ["advcc"], folder, payload) as (run, _):
        reply = run("/system/bin/sh", "check.sh", timeout=240)
    return device_results(paths, reply)


def device_results(paths: dict[str, Path], reply: str) -> int:
    result, end, trailer = reply.rpartition("\nADVCC_END")
    if not end or trailer.strip():
        raise RuntimeError("missing Android completion marker")
    parts = re.split(r"(?m)^ADVCC_RESULT (\d+) (\d+)\n", result + "\n")
    if len(parts) != 1 + 3 * len(paths) or parts[0].strip():
        raise RuntimeError("incomplete Android results\n" + reply[:300])
    failed = 0
    for i, name in enumerate(paths):
        index, status, log = parts[1 + i * 3:4 + i * 3]
        if int(index) != i:
            raise RuntimeError("misordered Android results")
        try:
            check(name, int(status), log, native=False, source=paths[name].name)
        except RuntimeError as error:
            print(f"FAIL Android {name}: {error}", file=sys.stderr)
            failed += 1
    return failed


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--gcc-source", type=Path, help="trusted releases/gcc-14.2.0 checkout")
    parser.add_argument("--manifest", action="store_true", help="list digests only, no compiler needed")
    parser.add_argument("--cxx", action="append", default=[], help="repeat for GCC and Clang")
    parser.add_argument("--advcc", help="host advcc")
    parser.add_argument("--android-dir", type=Path)
    parser.add_argument("--case", choices=sorted(SOURCES), action="append")
    args = parser.parse_args()
    cases = list(dict.fromkeys(args.case or SOURCES))
    if args.manifest:
        if args.advcc or args.cxx or args.android_dir or args.gcc_source:
            parser.error("--manifest only takes optional --case filters")
        for name in cases:
            print(f"{SOURCES[name]}  {(SOURCE_DIR / name).as_posix()}")
        return 0
    if not args.gcc_source or not (args.advcc or args.cxx or args.android_dir):
        parser.error("provide --gcc-source and at least one compiler or device")
    tools = [(c, True) for c in args.cxx]
    if args.advcc:
        tools.append((args.advcc, False))
    failed = 0
    with tempfile.TemporaryDirectory(prefix="advcc-sema-") as temp:
        folder = Path(temp)
        inputs = folder / "inputs"
        inputs.mkdir()
        paths = {}
        for i, name in enumerate(cases):
            path = inputs / f"case{i}.cpp"
            path.write_bytes(checked_bytes(args.gcc_source, name, SOURCES))
            paths[name] = path
        for compiler, native in tools:
            errors = 0
            for name, path in paths.items():
                try:
                    host(name, path, compiler, native=native)
                except (OSError, subprocess.TimeoutExpired, RuntimeError) as error:
                    errors += 1
                    print(f"FAIL {compiler} {name}: {error}", file=sys.stderr)
            print(f"{compiler}: {len(cases) - errors}/{len(cases)} checks passed")
            failed += errors
        if args.android_dir:
            errors = device(args.android_dir, paths, folder)
            print(f"Android: {len(cases) - errors}/{len(cases)} checks passed")
            failed += errors
    rejected = sum(name in ERRORS for name in cases)
    print(f"{len(cases) - rejected} positive sources, {rejected} negative sources, {failed} failed checks")
    return int(bool(failed))


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, subprocess.TimeoutExpired, RuntimeError, ValueError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
