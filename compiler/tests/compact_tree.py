#!/usr/bin/env python3
"""The packed tree check is an image precondition, independent of optimization."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile


def check(cc, ar, root):
    def invoke(*args, fault=False):
        out = subprocess.run([cc, *args], cwd=root, text=True, capture_output=True, timeout=120)
        if fault:
            if out.returncode == 0 or not re.search(r"initialization failed at PC \d+ \(trap\) code 11\b", out.stderr):
                raise RuntimeError(f"expected tree layout trap: {out.args}: {out.stdout} {out.stderr}")
        elif out.returncode:
            raise RuntimeError(f"{out.args}: {out.stdout} {out.stderr}")
        return out.stdout

    # Simulate a hostile constructor changing writable metadata. Checking
    # lazily would miss the too-large VM and reject the second insertion
    # in a supported VM after the script deliberately changes the cell.
    (root / "driver.cpp").write_text("""
        #include <map>
        int more();
        unsigned overwrite() {
            unsigned& size = *reinterpret_cast<unsigned*>(2u);
            unsigned original = size;
            size = original > (1u << 21) ? 42u : (1u << 22);
            return original;
        }
        unsigned actual = overwrite();
        int main() {
            std::map<int, int> m;
            m[1] = 5;
            return m.at(1) + more();
        }
    """, encoding="utf-8")
    (root / "more.cpp").write_text("""
        #include <set>
        int more() {
            std::set<int> s;
            s.insert(2);
            return *s.begin();
        }
    """, encoding="utf-8")
    # An empty header already stores its own address. Its construction
    # requires the same check even when no node is ever allocated.
    (root / "local.cpp").write_text("""
        #include <set>
        inline bool empty() {
            std::set<int> s;
            return s.begin() == s.end();
        }
        int main() {return empty() ? 8 : -1;}
    """, encoding="utf-8")
    (root / "global.cpp").write_text("""
        #include <map>
        std::map<int, int> table;
        int main() {return table.cbegin() == table.cend() ? 9 : -1;}
    """, encoding="utf-8")
    (root / "unused.cpp").write_text("""
        #include <set>
        int plain();
        extern std::set<int> declaration;
        constexpr std::set<int>* pointer = nullptr;
        int dormant() { std::set<int> s; s.insert(1); return *s.begin(); }
        int main() {return !pointer && sizeof(declaration) > 0 ? plain() : -1;}
    """, encoding="utf-8")
    # A global function pointer pulls the tree member from the same
    # archive where unused.cpp pulls only the ordinary member.
    (root / "plain.cpp").write_text("int plain() {return 4;}", encoding="utf-8")
    (root / "indirect.cpp").write_text("""
        int more();
        int (*callback)() = &more;
        int main() {return callback();}
    """, encoding="utf-8")
    # The first node's value is in the very last VM cell. Subsequent
    # rotations and a two-child erase must preserve that node's address.
    (root / "edge.cpp").write_text("""
        #include <set>
        constexpr unsigned limit = 1u << 21;
        unsigned top = limit;
        unsigned live;
        void* operator new(unsigned n) {
            if (n != 2 || top < limit - 8) __adv_trap(51);
            top -= n;
            live |= 1u << ((limit - top) / 2);
            return reinterpret_cast<void*>(top);
        }
        void operator delete(void* p) {
            if (!p) return;
            unsigned a = reinterpret_cast<unsigned>(p);
            if (a >= limit || a < top || a % 2 != 0) __adv_trap(52);
            unsigned bit = 1u << ((limit - a) / 2);
            if (!(live & bit)) __adv_trap(53);
            live ^= bit;
        }
        int main() {
            {
                std::set<int> s{6, 2, 4, 8, 1};
                auto saved = s.find(6);
                if (saved == s.end() || reinterpret_cast<unsigned>(&*saved) != limit - 1) return -1;
                if (!s.erase(4) || s.find(6) != saved || *saved != 6) return -2;
                if (*s.begin() != 1 || *s.rbegin() != 8 || s.size() != 4) return -3;
            }
            return live == 0 ? 42 : -4;
        }
    """, encoding="utf-8")
    for name in ("driver", "more", "local", "global", "unused", "plain", "indirect", "edge"):
        invoke("-c", name + ".cpp", "-o", name + ".o")
    subprocess.run([ar, "rcs", "libpack.a", "more.o", "plain.o"], cwd=root, check=True, timeout=120)
    pair = ["driver.o", "more.o", "-lnew"]
    text = invoke("-O0", "--emit-ir", *pair)
    marker = re.findall(r"^(f\d+) std::__adv_requires_compact_tree ", text, re.M)
    if len(marker) != 1 or len(re.findall(r"call " + marker[0] + r"\b", text)) != 1:
        raise RuntimeError("expected one linked check, called only from initialization")
    for opt in ("-O0", "-O1", "-O2"):
        supported = ["--run", opt, "--words", str(1 << 21)]
        large = ["--run", opt, "--words", str((1 << 21) + 1)]
        if invoke(*supported, "--repeat", "2", *pair).split() != ["7", "7"]:
            raise RuntimeError(f"{opt}: invalid result at exact memory limit")
        invoke(*large, *pair, fault=True)
        for name, expected in (("local.o", "8"), ("global.o", "9")):
            if invoke(*supported, name, "-lnew").strip() != expected:
                raise RuntimeError(f"{opt}: invalid empty tree at exact memory limit: {name}")
            invoke(*large, name, "-lnew", fault=True)
        if invoke(*large, "unused.o", "libpack.a", "-lnew").strip() != "4":
            raise RuntimeError(f"{opt}: unreachable tree code affected the image")
        if invoke(*supported, "indirect.o", "libpack.a", "-lnew").strip() != "2":
            raise RuntimeError(f"{opt}: invalid indirect tree call")
        invoke(*large, "indirect.o", "libpack.a", "-lnew", fault=True)
        if invoke(*supported, "edge.o").strip() != "42":
            raise RuntimeError(f"{opt}: access failed at the top of memory")
        invoke(*large, "edge.o", fault=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--advcc", required=True, type=Path)
    parser.add_argument("--advar", type=Path)
    args = parser.parse_args()
    cc = args.advcc.resolve()
    ar = args.advar.resolve() if args.advar else cc.with_name("advar" + cc.suffix)
    with tempfile.TemporaryDirectory() as directory:
        check(cc, ar, Path(directory))
