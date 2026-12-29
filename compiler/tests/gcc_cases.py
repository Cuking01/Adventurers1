#!/usr/bin/env python3
"""Run selected GCC 14.2.0 g++.dg tests against native compilers and advcc.

Pass --gcc-source pointing at a trusted checkout of releases/gcc-14.2.0.
No downloads or checkout changes. Native compilers run the original sources.
Tests where the native references disagree are available through explicit --case.
"""
from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import re
import runpy
import shlex
import subprocess
import sys
import tempfile

# gcc-mirror/gcc, releases/gcc-14.2.0, gcc/testsuite/g++.dg.
# Pin the exact bytes before executing any test natively. A sparse
# checkout containing the selected files is sufficient.
SOURCE_DIR = Path("gcc/testsuite/g++.dg")
SOURCES = {
    "cpp1z/aggr-base1.C": "4b4943a238ae7648700a453d5db97230b25ca85e1434dc4062d7986bbaf595d9",
    "cpp1z/aggr-base4.C": "ff1af80b891da44917815dde369e04c0bda61b791b1529555ad6ec398e953d1a",
    "cpp1z/aggr-base5.C": "4521b52bac04b845541ab7346d613797b008a032d72e8273b3d2237fceed66c7",
    "cpp1z/aggr-base6.C": "a14e6c4409c26c1320653d3685cb5b4832f6745aff8add271ccf9659eb0c524d",
    "cpp1z/decomp1.C": "07c275eba5d3e36edfb9063ab2dedc8cfd1df4fe2f43aff49b245271dedd593d",
    "cpp1z/decomp27.C": "44e156f14107757feecc0dc19abd5992bdf9200d53da47226c4420edbbf63fd6",
    "cpp1z/decomp5.C": "2aab769cb6e3be454b7e1d90f912fd436d3d84bf62a3e484bc82ece379c359c1",
    "cpp1z/decomp7.C": "d0a9b9418ce8875a0a41dc88706868b7704a1a066339bd8b4c0b588649aec2e4",
    "cpp1z/decomp9.C": "91a60ae689dbd2dfc0e345501aca9d846c373241e5601004df4d9eb2828c9f31",
    "cpp1z/elide2.C": "9dddcd51568f64ea88e544c6df37c66b9c986ff60ddb9bd62b5a208e483e6701",
    "cpp1z/eval-order10.C": "4747f42ada3e86f0698653d52df71482f5722a58839cee24ba61743d396b35d3",
    "cpp1z/eval-order2.C": "02f4f85b7521699add91a9a200c2645483c971c539275ddcad3cd0531231c411",
    "cpp1z/eval-order3.C": "14382f606b183c4ab5529691c659b8fbeae9d5f6c1dfac414f3cf526e840f5f8",
    "cpp1z/eval-order4.C": "6e489b4e3a46da751ee52f4a26491867c340ad002327a390207cc32b21e8e4bb",
    "cpp1z/eval-order5.C": "d39cbcc98700f04f58fa161dba5ede2f1ba89ae4722d9ff45c95957bda949c62",
    "cpp1z/eval-order6.C": "1e1c023c86ffffa5d41dab56cc246e9beb48b698c95e4d17634d9383cc7f5a98",
    "cpp1z/eval-order7.C": "31241361dc368fcee9b6e3bc2e410ba1afd4c0156a9fa91a44f0b38d22479f0b",
    "cpp1z/eval-order8.C": "32f1daab5fe703aa6fc58b44f151a310fd741e78911ba555e040a5d6ff90b446",
    "cpp1z/eval-order9.C": "069f8e67ef15234642a22a836025c4cfe0cff801367267115f8d90bcdb0e006b",
    "cpp1z/fold-lambda.C": "d1886efe49bca62eb8aaa4c240db5faf453715f2a175e91f27065a27f449649c",
    "cpp1z/fold1.C": "091717680f5651dd3f0bce27988f25a0dc0ae6b5852edbf791a84c4ab38861ac",
    "cpp1z/init-statement3.C": "46a60276166dbee963cef796b7d9249e697e0220d7192407612a1866ea685391",
    "cpp1z/init-statement7.C": "cbdc0c1b1adcaf90f607f971397814dddd9ec8ff60e76c28ffb89f5cf0fcaadf",
    "cpp1z/lambda-this2.C": "e1d944b1a268b7f37d5e4d9717003d1bf8c9f85cb2b03c31cc9289d511c0b5f6",
    "opt/bitfield1.C": "da697b91e4ec8bed385079f086aeabd691c32d7c9dc3a1e2213d0edbbf614893",
    "opt/bool1.C": "b78bc878c614e0c3d8f434e9f9a736392a2ebb47b09da7feb1d5b3ec280cfb83",
    "opt/call2.C": "e31829d376be908bcdb6a66c080f13b0c3bffa98186105861abc72b63ffcfbb2",
    "opt/call3.C": "d772554d3f5321c01ec142075eec88810339995cccd2def4d7f4cda3ac829764",
    "opt/cond1.C": "c84ad2912b43f2685da678aa89c17b3a7225f2cafe8aa00e352ba9a200bd58b6",
    "opt/const2.C": "020aa31c4357e191c8835e05687c94d746b0a7f6a0fcbc465e9518a048420c6c",
    "opt/dtor1.C": "01a98b96312e3d35cad28fb48fbff12447f8a3fd0e92c38f87314e65a8af19a5",
    "opt/enum1.C": "baad45f541cbc7094fbf728cfac0dd9f06525657c6d036452fe46a473b0df5d6",
    "opt/fold2.C": "bd048c1b22a1115c56a141f0203e234f90d52468a96f937704baf5e98b3a11b9",
    "opt/fold3.C": "5d87341a66da4c2a84c687cd1deb78c02f64daebb14cb6fcd9c51e7b2b0473c8",
    "opt/inline9.C": "c2fabe20a933af67e660b7cb2aac3f6dd7a8b74aace110104a60342dbc9fa728",
    "opt/loop1.C": "40f97170c8f98d3102cbc2df558c883b87f5c8a9a03cdf0464c63f5e4ef1141a",
    "opt/nrv10.C": "8335071a3509b3cb24b98a7af56906fcfd42e232156b29d7e865bb328ee30f99",
    "opt/nrv13.C": "8078a777b58d0fe1d3b536e7657bb2a4484d9593bc16b870e2545b7edfe1151e",
    "opt/nrv2.C": "8535100df58d1881586022b4ba5ca6c9666636df0cb33afabbac382619611175",
    "opt/nrv3.C": "784780e86278c897f4c6add6bd619d8ed740cc2dbc657dcd98627d38a405aa66",
    "opt/nrv4.C": "15c7f0ac47968c24f4425dada4aeb874e93789a4aecf8159a21fed649daa579c",
    "opt/nrv6.C": "5773ab41cc86dfaef1aced7b57c0d43794b402db701a706a68bef6e8b5644569",
    "opt/pr104334.C": "6a50b7128a847af51000ebfc3abcd3fc06357edbcc7716325325c519d096f8c9",
    "opt/pr36185.C": "e2a99476ab1391a6405c80de347b14bc4cf56e62a790d4b9125175ffb71a8649",
    "opt/pr42508.C": "b08d8aaf818e556b73590bf71be22b83a97a0a8115fa0232108fc9fc52b0e011",
    "opt/pr43655.C": "54a4578ac8be18e99b1eeec299134d59d5c28608b992a0ef411e4054fc490780",
    "opt/pr60912.C": "2652dae77b4e65dc52bf1381abb9776a6acae3eb36f6cc288356657d9d129ad9",
    "opt/pr71528.C": "c0f8302aeb444be2d15b70963834ad60d5f1a0a1fe4a47a0d34915e3c63dd92d",
    "opt/pr91351.C": "26d1b47aa4424af0c3149fb814c364ea3824b0cedd63531d01992eb382c5c88b",
    "opt/pr96722.C": "368b1d8610762bf63d0228d3c05ff6993379e9fac26066ff1871a819232e3b47",
    "opt/preinc1.C": "1e9e8f35e3fa3f1a161088171f73d7ac504d28165236e3192e68c6775794ab70",
    "opt/static5.C": "7120e99213c3ce0b2fc5c4bb642c7286de77f565cc1b97dd1f262b6696afdbe6",
    "opt/static6.C": "d2cdbe4943c9f8db0e005f7e0b42f3713cec041f329b64f4a8eee24066197f92",
    "opt/vrp2.C": "8f1a204145b2ce880ba34cb928b0704c7798e06c618c9e0b7de988e2e6ac3d1f",
    "rtti/pr83534.C": "f95748e660baaa6967719f125e332e0bb594c9e813b264b6f274eeebb9c01a31",
    "torture/pr103040.C": "fcdfa8012585bef393dc398f2568dfb276004226d158c3d779de559e368d4bf7",
    "torture/pr105189.C": "7a83d8268378d4eea3670723a9871d18c56f1132d68a0dac014c7f03c664fc45",
    "torture/pr106131.C": "db6a80400e9fc8441d439661bdd2d32fb4e021b48b32b329306ca12b6ebfcc46",
    "torture/pr108166.C": "aeaf62b1281aac326fd46d2326aae4e7b06990e2024a8d564e78dc7c57b35727",
    "torture/pr44492.C": "a1ba3613fb6066ab57f9bbcaac75cb66e83232d65e01e6f5ce5e886f1713d12e",
    "torture/pr49394.C": "8e5ca0e8d267e479e8426649233438fea478cc7b3f9c817f2514354bd08005cf",
    "torture/pr59163.C": "c17d0c0f00b1d8bab266dd9e27c9bcd4b66758467fc3eac537a3627df8244917",
    "torture/pr71792.C": "9f371268a6d8614f7f9d37a267170f034077e1f1d1f3ef689e976a37132f196a",
    "torture/pr71874.C": "b9117015367174edfc4d661610d3563e70b44f55abd3c07dfbe2f1d1a1d56936",
    "torture/pr78812.C": "eda57b99d02658da14e4807c436d814be4661084b77c24ed6962b53239fcc010",
    "torture/pr79180.C": "df0fbfa77edbe1d225d96f68135fa838973f1a30b9feb754836c80b67791904d",
    "torture/pr80129.C": "f2c9ea59a9c92816840ca84c34812655a34a7c29b6431279d38c4a28328cc591",
    "torture/pr81365.C": "655f0ae49eecbc4dfa1ac545f0529872e68f6dd2dd0b7f4526b58cfd66cd8eea",
    "torture/pr81877.C": "3af1b30ee4aebdd4f2c4a3185819e8eeb5e5c39813ad3f7d31481fc9b918ae19",
    "torture/pr84502.C": "601e833b6aa12b6a139912fd96691f54c7e79b04ef286cd73e2ac04a7c42589b",
    "torture/pr94303.C": "86d1e03cdbf56a4c5b0a8f4ffe32252766a4248749c1ab1a5a0da08ee681e189",
    "torture/pr95493.C": "bcd4752db5ca6d6bd46dbd974383356252b2c2d341e8055adcdf0bbc48916f2d",
}

# Keep the native reference check, but never count these as VM successes.
EXCLUDED = {
    "cpp1z/eval-order3.C": 'extern "C" and C varargs',
    "opt/nrv2.C": "requires optional named return value optimization",
    "rtti/pr83534.C": "noexcept as part of the function type",
    "torture/pr44492.C": "inline assembly",
    "torture/pr49394.C": "exceptions",
    "torture/pr95493.C": "vector extensions, inline assembly and printf",
    "torture/pr108166.C": "GNU omitted middle operand",
}
DYNAMIC = {"cpp1z/eval-order2.C", "opt/pr42508.C", "opt/pr60912.C", "torture/pr106131.C"}
DISPUTED = {
    "cpp1z/elide2.C": "DR 1697 lifetime, GCC 13 passes but Clang 18 aborts",
}


def checked_bytes(root: Path, case: str, hashes: dict[str, str] = SOURCES) -> bytes:
    data = (root / SOURCE_DIR / case).read_bytes()
    if hashlib.sha256(data).hexdigest() != hashes[case]:
        raise ValueError(f"{case}: expected unchanged GCC 14.2.0 source (LF)")
    return data


def vm_source(name: str, data: bytes) -> bytes:
    # GCC optimization hints have no equivalent here. Preserve original
    # source order and assertion locations, apart from the two prefix lines.
    prefix = (b"#define __builtin_abort() __adv_trap(__LINE__)\n"
              b"#define __attribute__(x)\n")
    if name in ("torture/pr59163.C", "cpp1z/decomp1.C", "cpp1z/decomp7.C"):
        # The script ABI has a single float and integer width. All values
        # here are small exact integers and no test depends on byte sizes.
        data = data.replace(b"float ", b"double ").replace(b".0f", b".0")
        data = data.replace(b"signed char ", b"int ")
    if name.startswith("opt/") or name in ("cpp1z/eval-order5.C", "cpp1z/lambda-this2.C"):
        data = re.sub(rb'extern "C" void abort\s*\((?:void)?\);', b'#define abort() __builtin_abort()', data)
    if name == "opt/fold2.C":
        # Only exit(0), the final statement in main.
        data = data.replace(b'extern "C" void exit (int);', b'#define exit(status) return status')
    if name in ("opt/call3.C", "opt/inline9.C", "opt/nrv4.C"):
        data = data.replace(b"short int ", b"int ").replace(b"short ", b"int ")
    if name == "opt/enum1.C":
        data = data.replace(b"unsigned char", b"unsigned")
    if name == "opt/vrp2.C":
        data = data.replace(b"__null", b"nullptr")
    if name in ("torture/pr71874.C", "torture/pr81365.C"):
        prefix += b"#include <cstring>\n"
        for op in (b"memmove", b"strcmp", b"memcpy", b"memset"):
            data = data.replace(b"__builtin_" + op, b"std::" + op)
    return prefix + data.replace(b"#pragma GCC ivdep", b"")


def invoke(argv: list, cwd: Path, *, vm=False) -> None:
    proc = subprocess.run(argv, cwd=cwd, text=True, capture_output=True, timeout=90)
    if proc.returncode or (vm and proc.stdout.strip() != "0"):
        raise RuntimeError(f"{argv[0]} (status {proc.returncode}): "
                           f"{proc.stdout.strip()} {proc.stderr.strip()}")


def device(build: Path, sources: dict[str, bytes]) -> tuple[int, int]:
    """Use one device transfer. Preserve the case and level on each failure."""
    root = Path(__file__).resolve().parents[2]
    targets = runpy.run_path(str(root / "tools/test-advcc-targets.py"))
    library = targets["binaries"](build, ["advcc"])["advcc"].parent / "lib/libnew.a"
    with tempfile.TemporaryDirectory(prefix="advcc-gcc-device-") as temp:
        folder = Path(temp)
        inputs = folder / "inputs"
        inputs.mkdir()
        script = folder / "gcc.sh"
        tags = []
        with script.open("w", encoding="utf-8") as out:
            print("set -eu", file=out)
            for index, (name, data) in enumerate(sources.items()):
                file = f"case{index}.cpp"
                (inputs / file).write_bytes(data)
                libs = "-lnew" if name in DYNAMIC else ""
                for level in range(3):
                    tag = f"{name} -O{level}"
                    tags.append(tag)
                    print(f"if result=$(timeout 30 ./advcc -nostdinc++ -Istdlib -L. -O{level} "
                          f"--run inputs/{file} {libs} 2>&1) && [ \"$result\" = 0 ]; then", file=out)
                    print("  echo PASS", shlex.quote(tag), file=out)
                    print("else echo FAIL", shlex.quote(tag), '\"$result\"; fi', file=out)
        payload = [inputs, script, root / "compiler/stdlib", library]
        with targets["android"](build, ["advcc"], folder, payload) as (run, _):
            lines = run("/system/bin/sh", "gcc.sh", timeout=180).splitlines()
    if lines == ["PASS " + tag for tag in tags]:
        return len(tags), 0
    if len(lines) != len(tags) or not all(
            line == f"PASS {tag}" or line.startswith(f"FAIL {tag} ") for line, tag in zip(lines, tags)):
        raise RuntimeError("unexpected Android diagnostics:\n" + "\n".join(lines))
    errors = [line for line in lines if line.startswith("FAIL ")]
    for line in errors:
        print(line, file=sys.stderr)
    return len(tags) - len(errors), len(errors)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--gcc-source", type=Path)
    parser.add_argument("--manifest", action="store_true",
                        help="print a sha256sum checklist, including separate probes, and exit")
    parser.add_argument("--advcc", type=Path, help="also execute -O0, -O1 and -O2")
    parser.add_argument("--android-dir", type=Path, help="also check the three levels on Android")
    parser.add_argument("--cxx", action="append", default=[], help="repeat for native references")
    parser.add_argument("--case", action="append", choices=sorted(SOURCES))
    args = parser.parse_args()
    if args.manifest:
        if args.advcc or args.android_dir or args.cxx or args.gcc_source:
            parser.error("--manifest only takes optional --case filters")
        for name in sorted(set(args.case or SOURCES)):
            print(f"{SOURCES[name]}  {(SOURCE_DIR / name).as_posix()}")
        return 0
    if not args.gcc_source:
        parser.error("--gcc-source is required for execution")
    if not (args.advcc or args.cxx or args.android_dir):
        parser.error("supply --advcc, --android-dir and/or --cxx")
    if args.case:
        cases = list(dict.fromkeys(args.case))
    else:
        cases = sorted(SOURCES.keys() - DISPUTED.keys())
        for name, reason in DISPUTED.items():
            print(f"Separate probe (--case {name}): {reason}")
    tablet = {}
    native = vm = failed = skipped = 0
    # Resolve relative executable paths before entering the temporary directory.
    cxx = [str(Path(c).absolute()) if Path(c).is_file() else c for c in args.cxx]
    for name in cases:
        try:
            data = checked_bytes(args.gcc_source, name)
        except (OSError, ValueError) as e:
            print(e, file=sys.stderr)
            failed += 1
            continue
        with tempfile.TemporaryDirectory(prefix="advcc-gcc-") as folder:
            directory = Path(folder)
            original, adapted = directory / "case.C", directory / "case.cpp"
            original.write_bytes(data)
            for command in cxx:
                exe = directory / "native.exe"
                try:
                    invoke([command, "-std=c++17", "-O2", original, "-o", exe], directory)
                    invoke([exe], directory)
                    native += 1
                except (RuntimeError, OSError, subprocess.TimeoutExpired) as e:
                    print(f"FAIL {name} {command}: {e}", file=sys.stderr)
                    failed += 1
            if not (args.advcc or args.android_dir):
                continue
            if name in EXCLUDED:
                skipped += 1
                print(f"SKIP VM {name}: {EXCLUDED[name]}")
                continue
            source = vm_source(name, data)
            if args.android_dir:
                tablet[name] = source
            if not args.advcc:
                continue
            adapted.write_bytes(source)
            options = ["-lnew"] if name in DYNAMIC else []
            for mode in ("-O0", "-O1", "-O2"):
                try:
                    invoke([args.advcc.absolute(), mode, "--run", adapted, *options],
                           directory, vm=True)
                    vm += 1
                except (RuntimeError, OSError, subprocess.TimeoutExpired) as e:
                    print(f"FAIL {name} {mode}: {e}", file=sys.stderr)
                    failed += 1
    android = 0
    if tablet:
        android, errors = device(args.android_dir, tablet)
        failed += errors
    print(f"{len(cases)} sources, {native} native runs, {vm} host VM runs, {android} Android VM runs, "
          f"{skipped} VM exclusions, {failed} failures")
    return int(bool(failed))


if __name__ == "__main__":
    raise SystemExit(main())
