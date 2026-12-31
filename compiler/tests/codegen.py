"""Small code-quality contracts for the shared optimizer and advcc.

Check opcodes, total instruction limits and actual decision costs. Allow the
register allocator to choose any slots, and keep execution checks independent
of the disassembler.
"""
from __future__ import annotations

import argparse
from collections import Counter
from pathlib import Path
import re
import subprocess
import tempfile
from typing import NamedTuple


class Probe(NamedTuple):
    program: str
    must: str
    limit: int
    runs: tuple
    global_limit: int | None = None
    ordered: str = ""

    def commands(self):
        yield ["-S"]
        for args, _, _ in self.runs:
            yield ["--stats", "--run", *(s for a in args for s in ("--arg", str(a)))]

    def verify(self, responses: list[tuple[str, str]]) -> None:
        if len(responses) != 1 + len(self.runs):
            raise RuntimeError(f"{self.program}\nincomplete codegen results")
        asm = responses[0][0]
        ops = re.findall(r"^\s*\d+\s+([A-Z0-9]+)\b", asm, re.M)
        missing = Counter(self.must.split()) - Counter(ops)
        if missing or len(ops) > self.limit or "RET" not in ops:
            raise RuntimeError(f"{self.program}\nmissing {dict(missing)}, limit {self.limit}\n{asm}")
        remaining = iter(ops)
        if not all(op in remaining for op in self.ordered.split()):
            raise RuntimeError(f"{self.program}\nexpected in order: {self.ordered}\n{asm}")
        for (args, expected, budget), (value, stats) in zip(self.runs, responses[1:]):
            if self.global_limit is not None:
                cells = re.search(r"globals (\d+)", stats)
                if not cells or int(cells[1]) > self.global_limit:
                    raise RuntimeError(f"{self.program}\nexpected at most {self.global_limit} globals\n{stats}")
            cost = re.search(r"decision cost (\d+)/", stats)
            if value.strip() != str(expected) or not cost or int(cost[1]) > budget:
                raise RuntimeError(f"{self.program}\n{args}: expected {expected} within {budget} steps\n"
                                   f"{asm}\n{value}\n{stats}")


def probes() -> list[Probe]:
    cases = []

    def probe(program, must, limit, runs=(), *, global_limit=None, ordered=""):
        cases.append(Probe(program, must, limit, tuple(runs), global_limit, ordered))

    def integer(expression, required, limit, runs=(), signed=False):
        t = "int" if signed else "unsigned"
        probe(f"{t} decide({t} a, {t} b, {t} c) {{return {expression};}}", required, limit, runs)

    # SYS observes the entire cell, including the two reserved fields. Its
    # address escapes, so dead stores cannot explain a one-instruction init.
    packet = """struct Packet {
        unsigned slot : 4 = 0;
        unsigned spare : 28 = 0;
        unsigned team : 1 = 0;
        unsigned tag : 31 = 0;
    }; """
    for init in ("{}", "{3, 4, 1, 5}"):
        probe(packet + "unsigned decide() { Packet p" + init +
              "; return __builtin_sys(1, &p, 1); }", "MOV SYS", 4)
    for init in ("{a, 0, b, 0}", "{}; p.slot = a; p.team = b"):
        probe(packet + "unsigned decide(unsigned a, unsigned b) { Packet p" + init +
              "; return __builtin_sys(1, &p, 1); }", "SYS", 5)
    # A fault observes the preceding write. Each SYS can read and replace
    # the packet, so its successor must update the newly returned cell.
    probe(packet + """
        unsigned decide(unsigned x, unsigned y) {
            Packet p{};
            p.slot = x;
            p.spare = 11 / y;
            auto seen = __builtin_sys(1, &p, 1);
            p.slot = 3;
            return seen + __builtin_sys(2, &p, 1);
        }""", "", 9, ordered="BFI UDIV BFI SYS BFI SYS")
    probe("#include <cstring>\n" + packet + """
        unsigned decide() {
            Packet p{3, 4, 1, 5};
            unsigned word;
            std::memcpy(&word, &p, 1);
            return word;
        }""", "", 4, [((), (5 << 33) | (1 << 32) | (4 << 4) | 3, 4)])
    # Also exercise a one-trip copy after the field updates. Promoting the
    # newly fixed local addresses should avoid a pair of reloads at return.
    probe("#include <cstring>\n" + packet + """
        unsigned raw(const Packet& p) {
            unsigned word;
            std::memcpy(&word, &p, 1);
            return word;
        }
        unsigned decide(unsigned a, unsigned b) {
            Packet p{};
            p.slot = a;
            p.team = b;
            return raw(p);
        }""", "BFI BFI", 4, [((31, 3), (1 << 32) | 15, 4), ((16, 2), 0, 4)])
    # Partial coverage keeps even the unnamed and high bits. Both sources
    # overflow their slices on the first run and clear them on the second.
    seed = 0x5555555555555555
    mask = (2047 << 14) | 31
    probe("""#include <cstring>
        struct Partial { unsigned lo : 5; unsigned : 9; unsigned hi : 11; };
        unsigned decide(unsigned seed, unsigned x, unsigned y) {
            Partial p;
            std::memcpy(&p, &seed, 1);
            p.lo = x;
            p.hi = y;
            unsigned word;
            std::memcpy(&word, &p, 1);
            return word;
        }""", "", 20, [((seed, 61, 4095), (seed & ~mask) | (2047 << 14) | 29, 20),
                       ((2**64 - 1, 0, 0), (2**64 - 1) ^ mask, 20)])

    # A literal directly in the loop header can also supply the stride.
    probe("""unsigned decide(unsigned addr) {
        auto p = reinterpret_cast<unsigned*>(addr);
        for (unsigned i = 0; i < 1u; ++i) ++p[i];
        return *p;
    }""", "", 4, [((4000,), 1, 4)])

    # The two independently formed addresses may name the same cell.
    probe("int row[8]; int decide(int i,int j,int v){row[i]=v;return row[j];}",
          "STX LDX", 3, [((0, 0, 42), 42, 3), ((0, 7, 42), 0, 3), ((7, 7, -6), -6, 3)])
    # The indexed store can change the very index used by the next load.
    # An unordered comparison and negative zero must both skip the bad index.
    probe("""#include <bit>
        int cells[2];
        int decide(unsigned long long bits, int i) {
            if (!(std::bit_cast<double>(bits) < 0.0)) return 7;
            cells[cells[i]] = 1;
            return cells[cells[i]];
        }""", "JFLT STX LDX", 7,
          [((0xbff0000000000000, 0), 0, 5), ((0xbff0000000000000, 1), 1, 5),
           ((0x7ff8000000000001, -8193), 7, 3), ((0x8000000000000000, -8193), 7, 3)])
    # Static stores and endpoints-first stores through a variable pointer.
    probe("int row[8]; int decide(int i){row[0]=row[1]=row[2]=row[3]="
          "row[4]=row[5]=row[6]=row[7]=42; return row[i];}",
          "FILL", 5, [((0,), 42, 5), ((7,), 42, 5)])
    probe("int row[9]; int decide(int i){int* p=row+i; p[0]=42;"
          "p[1]=p[2]=p[3]=p[4]=p[5]=p[6]=p[7]=42; return row[7];}",
          "FILL", 6, [((0,), 42, 6), ((1,), 42, 6)])
    args = [((-1, 0, 10), 11, 3), ((0, 0, 10), 10, 3)]
    probe("int decide(int a, int b, int c) { c += a < b; return c; }", "SLT SUB", 3, args)
    for expr in ("(a < b) + c", "c + (a < b ? 1 : 0)"):
        integer(expr, "SLT SUB", 3, args, signed=True)
    integer("c - (a < b)", "SLT ADD", 3, [((-1, 0, 1), 0, 3)], signed=True)
    integer("c + (a < b)", "ULT SUB", 3, [((0, 1, 10), 11, 3), ((2**64-1, 0, 10), 10, 3)])
    integer("c + (a < b ? 4 : 0)", "SLT IMAD", 3, [((1, 2, -1), 3, 3)], signed=True)
    integer("c - (a < b ? 4 : 0)", "SLT IMAD", 3, [((1, 2, 3), -1, 3)], signed=True)
    integer("a * b - 3", "IMAD", 2, [((4, 5, 0), 17, 2)], signed=True)
    integer("a + b - 3", "IADD3", 2, [((4, 5, 0), 6, 2)], signed=True)
    # Three names alias the same backing array. A single reference cell
    # suffices and a by-value declaration needs just the three copied words.
    probe("int row[3]={1,2,3};auto& [x,y,z]=row;int decide(){return x+ ++y+z;}",
          "", 7, [((), 7, 7)], global_limit=4)
    probe("int row[3]={1,2,3};auto [x,y,z]=row;int decide(){return x+ ++y+z+row[0];}",
          "", 9, [((), 8, 5)], global_limit=6)
    # Two comparisons can describe an interval. Keep the wrap across
    # signed zero and distinguish the complement from a second &&.
    probe("int decide(int x) {return x >= -42 && x < 57;}", "SUB ULE NEG", 4,
          [((x,), int(-42 <= x < 57), 4) for x in (-2**63, -43, -42, 0, 56, 57, 2**63 - 1)])
    probe("int decide(unsigned x) {return x < 65 || x > 90;}", "SUB ULT NEG", 4,
          [((x,), int(x < 65 or x > 90), 4) for x in (0, 65, 90, 91, 2**64 - 1)])
    probe("int decide(int x) {return 32 > x && x >= 0;}", "ULE NEG", 3,
          [((x,), int(0 <= x < 32), 3) for x in (-1, 0, 31, 32)])
    integer("c + ((a < b) << 5)", "ULT IMAD", 3, [((1, 2, 7), 39, 3), ((2, 1, 7), 7, 3)])
    integer("(a < b) * c", "SLT AND", 3, [((-8, 0, -1), -1, 3), ((0, -8, 11), 0, 3)], signed=True)
    integer("c - (a < b) * 5", "SLT IMAD", 3, [((-8, 0, -1), -6, 3)], signed=True)
    integer("c | ((a >= 65 && a <= 90) << 5)", "SUB ULE LOP3", 4,
            [((65, 0, 65), 97, 4), ((64, 0, 64), 64, 4)])
    integer("(c & ~32u) | ((a < b) << 5)", "ULT BFI", 3,
            [((1, 2, 7), 39, 3), ((2, 1, 39), 7, 3)])
    # Simplifying a boolean subscript must preserve scalar replacement.
    probe("unsigned decide(unsigned a,unsigned b) {unsigned v[2]={a,b};return v[a<b];}",
          "UMAX", 2, [((3, 4), 4, 2), ((9, 2), 9, 2)])
    integer("a < 0 ? a : 0", "SMIN", 2, signed=True)
    probe("int decide(double a, double b, int c) {return c + (a < b);}", "FLT SUB", 3,
          [(("-0", "0", 2), 2, 3), (("-1.5", "2", 3), 4, 3)])
    # The second use needs a real 0/1 value, even if the add uses the mask directly.
    probe("int decide(int a, int b, int c) {bool x=a<b; c+=x; return c ^ int(x);}",
          "SLT", 5, [((1, 2, 3), 5, 5), ((2, 1, 4), 4, 5)])
    probe("int decide(int a, int b, int c) {bool x=a<b; return c+x+x;}",
          "SLT", 4, [((0, 1, 10), 12, 4)])
    # Never hoist a faulting division over the guard. A comparison
    # against zero should continue to work on the base instruction set.
    integer("a < b ? c/a : 0", "JSLT SDIV", 5, [((0, 0, 2), 0, 3), ((1, 2, 3), 3, 3)], signed=True)
    integer("a != 0 ? c/a : 5", "JNZ SDIV", 5, [((0, 0, 2), 5, 3), ((2, 0, -7), -3, 3)], signed=True)
    integer("a == b ? c/a : 1", "JEQ SDIV", 5, [((0, 2, 5), 1, 3), ((2, 2, 7), 3, 3)], signed=True)
    probe("int decide(double a,double b,int i){return a<b ? 22/i : 9;}", "JFLT SDIV", 5,
          [(("-0", "0", 0), 9, 3), (("-0.5", "0", 2), 11, 3)])
    probe("int decide(double a,int i){return a==0.0 ? 7 : 22/i;}", "JFEQ SDIV", 5,
          [(("-0", 0), 7, 3), (("1", 2), 11, 3)])

    integer("(a >> 21) & 0x1fffffu", "BFE", 2, [((2**64-1, 0, 0), 2**21-1, 2)])
    integer("(a >> 63) != 0", "SHR", 2, [((2**63, 0, 0), 1, 2), ((5, 0, 0), 0, 2)])
    probe("unsigned decide(unsigned a) {return reinterpret_cast<unsigned>("
          "reinterpret_cast<int*>((a >> 26) & 0xffffu));}", "BFE", 2,
          [((2**64-1,), 65535, 2), ((5 << 26,), 5, 2)])
    integer("(a & ~(0x1fffffu << 21)) | ((b & 0x1fffffu) << 21)", "BFI", 2,
            [((2**63 + 3, 2**21 + 5, 0), 2**63 + 3 + (5 << 21), 2)])
    for expr, op in [
            ("a | (1u << b)", "BSET"), ("a & ~(1u << b)", "BCLR"), ("a ^ (1u << b)", "BTOG"),
            ("a & -a", "BLSI"), ("a & (a - 1)", "BLSR"), ("(a << 12) | (a >> 52)", "ROTL")]:
        integer(expr, op, 2)
    integer("((a & 0x5555555555555555u) << 1) | ((a >> 1) & 0x5555555555555555u)",
            "GREV", 2, [((1, 0, 0), 2, 2), ((2**63, 0, 0), 2**62, 2)])
    probe("""unsigned decide(unsigned a) {
        a = ((a & 0x00ff00ff00ff00ffu) << 8) | ((a >> 8) & 0x00ff00ff00ff00ffu);
        a = ((a & 0x0000ffff0000ffffu) << 16) | ((a >> 16) & 0x0000ffff0000ffffu);
        return (a << 32) | (a >> 32);
    }""", "GREV", 2, [((0x0102030405060708,), 0x0807060504030201, 2)])
    integer("(a & (1u << b)) != 0", "BTEST", 4, [((2**63, 63, 0), 1, 4)])
    for name, op in [("countl_zero", "CLZ"), ("countr_zero", "CTZ"), ("popcount", "POPCNT")]:
        probe(f"#include <bit>\nint decide(unsigned x) {{return std::{name}(x);}}",
              op, 2, [((0,), 0 if op == "POPCNT" else 64, 2)])
    high = 2**63
    probe("#include <bit>\nunsigned decide(unsigned x) {return std::bit_floor(x);}",
          "CLZ SHR", 6, [((0,), 0, 3), ((5,), 4, 4), ((2**64 - 1,), high, 4)])
    # The script library specifies zero for an unrepresentable ceiling.
    probe("#include <bit>\nunsigned decide(unsigned x) {return std::bit_ceil(x);}",
          "CLZ SHR", 8, [((0,), 1, 3), ((1,), 1, 3), ((5,), 8, 6),
                         ((high,), high, 6), ((high + 1,), 0, 6)])
    for name, op in [("rotl", "ROTL"), ("rotr", "ROTR")]:
        probe(f"#include <bit>\nunsigned decide(unsigned x,int n) {{return std::{name}(x,n);}}",
              op, 2, [((1, -1), 2**63 if name == "rotl" else 2, 2)])
    half = 0x3fe0000000000000
    one = 0x3ff0000000000000
    for name, positive, negative in [("trunc", 0, 0), ("floor", 0, one),
                                     ("ceil", one, 0), ("round", one, one)]:
        probe("#include <cmath>\nunsigned decide(unsigned bits) { return std::bit_cast<unsigned>("
              f"std::{name}(std::bit_cast<double>(bits))); }}", "FRINT", 2,
              [((half,), positive, 2), ((half + high,), negative + high, 2),
               ((high,), high, 2), ((0x7ff0000000000042,), 0x7ff0000000000042, 2)])
    # A nonzero start and an early exit should still advance one pointer.
    # Both the initial offset and the one-past bound are known after relocation.
    probe("int cells[64]; int decide(int target) { cells[target] = 1;"
          " for (int i = 3; i < 64; ++i) if (cells[i]) return 1; return 0; }",
          "JNE", 10, [((0,), 0, 188), ((3,), 1, 6), ((63,), 1, 186)])
    # The fixed column belongs in the base address of a scaled index.
    probe("int board[16][16]; int decide(int row, int n) { board[row][1] = n;"
          " board[15][15] += n * 2; return board[15][1] + board[15][15]; }",
          "IMAD IMAD", 5, [((15, 7), 21, 5), ((0, 7), 14, 5)])
    # Inlining the first loop can introduce a parallel swap, and the
    # second can place the loop exit between a continue and the latch.
    # Cost bounds cover the executed paths without prescribing slot IDs.
    corpus = Path(__file__).with_name("corpus")
    # One extra instruction avoids the five-trip aliasing loop. An
    # indexed load in the shorter version must not suppress unrolling.
    probe((corpus / "local_loops/state.cpp").read_text(encoding="utf-8"),
          "XOR", 30, [((), 31101, 836)])
    # All four initializers vanish if the loop stays. Counting their
    # stores in the one-instruction exception would allow 13 -> 18.
    probe("""using U = unsigned long long;
        U decide(U x, U y) {
            U row[4] = {y, x, y, x}, sum = 0;
            for (U i = 0; i < 4; ++i) {
                sum = ((x + sum) * x ^ x) * y;
                row[i] = sum;
            }
            return x ^ row[0] ^ row[1] ^ row[2] ^ row[3];
        }""", "", 13, [((3, 5), 171587, 34)])
    probe((corpus / "local_loops/countdown.cpp").read_text(encoding="utf-8"),
          "IMAD XOR", 18, [((), 27760, 1900)])
    probe((corpus / "control/branches.cpp").read_text(encoding="utf-8"),
          "", 24, [((), 458, 145)])
    return cases


def check(cc: Path, directory: Path) -> int:
    source = directory / "probe.cpp"
    cases = probes()
    for case in cases:
        source.write_text(case.program, encoding="utf-8")
        responses = []
        for flags in case.commands():
            proc = subprocess.run([cc, "-O2", source, *flags], capture_output=True, text=True, timeout=60)
            if proc.returncode:
                raise RuntimeError(f"{case.program}\n{proc.args}\n{proc.stdout}\n{proc.stderr}")
            responses.append((proc.stdout, proc.stderr))
        case.verify(responses)
    return len(cases)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--advcc", type=Path, required=True)
    with tempfile.TemporaryDirectory() as tmp:
        print(f"{check(parser.parse_args().advcc.resolve(), Path(tmp))} code quality checks passed")
