"""Host-only checks of the batch result reader, without an Android connection."""
from contextlib import redirect_stderr, redirect_stdout
from copy import deepcopy
import io
import json
from pathlib import Path
import runpy
import tarfile
import tempfile
from types import SimpleNamespace
import unittest

ROOT = Path(__file__).resolve().parents[2]
cost = runpy.run_path(str(ROOT / "compiler/bench/corpus_costs.py"))
targets = runpy.run_path(str(ROOT / "tools/test-advcc-targets.py"))


class CorpusCosts(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.bundle = Path(tmp.name) / "cases.tar"
        self.result = Path(tmp.name) / "result.json"
        self.cases = [SimpleNamespace(name=n, path=Path(n)) for n in ("basic/a.cpp", "basic/b.cpp")]
        self.rows = ["42 21 3 0 9", "42 14 3 0 5", "42 12 3 0 4"] * 2
        self.pack()

    def pack(self, library=b"runtime", stack=0, reverse=False):
        files = [(f"corpus/{case.name}", b"same-source") for case in self.cases]
        manifest = "".join(f"{stack} 1 {name}\n" for name, _ in files).encode()
        files.extend([("stdlib/vector", b"header"), ("libnew.a", library), ("cases.txt", manifest)])
        with tarfile.open(self.bundle, "w") as out:
            for name, data in reversed(files) if reverse else files:
                entry = tarfile.TarInfo(name)
                entry.size = len(data)
                out.addfile(entry, io.BytesIO(data))

    def capture(self):
        with redirect_stdout(io.StringIO()):
            targets["check_corpus"](self.bundle, self.cases, self.rows, True, self.result)
        return cost["read"](self.result)

    def test_input_identity(self):
        original = self.capture()
        self.pack(reverse=True)
        self.assertEqual(self.capture(), original)
        self.pack(library=b"changed")
        updated = self.capture()
        with self.assertRaisesRegex(ValueError, "support"):
            cost["matching"](original, updated, True, False)
        with redirect_stderr(io.StringIO()):
            self.assertEqual(len(cost["matching"](original, updated, False, True)), 2)
        self.pack(stack=1024)
        with self.assertRaisesRegex(ValueError, "runtime profile"):
            cost["matching"](original, self.capture(), False, False)

    def test_source_and_return_value(self):
        original = self.capture()
        updated = deepcopy(original)
        updated["cases"]["basic/a.cpp"]["source"] = "1" * 64
        with self.assertRaisesRegex(ValueError, "matched 1"):
            cost["matching"](original, updated, False, False)
        with redirect_stdout(io.StringIO()):
            self.assertEqual(cost["matching"](original, updated, True, False), ["basic/b.cpp"])
        updated["cases"]["basic/b.cpp"]["value"] += 1
        with redirect_stdout(io.StringIO()), self.assertRaisesRegex(ValueError, "result changed"):
            cost["matching"](original, updated, True, True)

    def test_offsetting_costs(self):
        original = self.capture()
        updated = deepcopy(original)
        updated["cases"]["basic/a.cpp"]["levels"][2]["decision_cost"] -= 2
        updated["cases"]["basic/b.cpp"]["levels"][2]["decision_cost"] += 1
        names = cost["matching"](original, updated, False, False)
        output = io.StringIO()
        with redirect_stdout(output):
            self.assertTrue(cost["report"](updated, original, names, 1))
        self.assertIn("+1 basic/b.cpp", output.getvalue())

    def test_ordered_images_with_unordered_file_listing(self):
        rows = self.capture()["cases"]
        files = [f"{i:064x}  ./{i}.o" for i in range(2)]
        files += [f"{10 * i + level + 16:064x}  ./{i}.{level}.advm"
                  for i in range(2) for level in range(3)]
        targets["attach_artifacts"](rows, targets["android_digests"](reversed(files)))
        self.assertEqual(rows["basic/b.cpp"]["advo"], f"{1:064x}")
        self.assertEqual(rows["basic/b.cpp"]["levels"][2]["advm"], f"{28:064x}")
        other = deepcopy(rows)
        with redirect_stdout(io.StringIO()):
            targets["compare_artifacts"]("peer", rows, other)
        other["basic/b.cpp"]["levels"][1]["advm"] = "f" * 64
        other["basic/a.cpp"]["advo"] = "f" * 64
        with self.assertRaisesRegex(RuntimeError, r"(?s)basic/a.cpp: advo.*basic/b.cpp: -O1 advm"):
            targets["compare_artifacts"]("peer", rows, other)
        for broken in (files[:-1], files + [files[0]], files + ["a" * 64 + "  ./extra.o"], ["bad data"]):
            with self.subTest(lines=len(broken)), self.assertRaises(RuntimeError):
                targets["attach_artifacts"](rows, targets["android_digests"](broken))

    def test_invalid_metrics(self):
        original = self.capture()
        self.rows[1] = "42 14 3 0 -1"
        with self.assertRaisesRegex(RuntimeError, "invalid cost"):
            self.capture()
        self.assertEqual(cost["read"](self.result), original)
        original["cases"]["basic/a.cpp"]["levels"].pop()
        self.result.write_text(json.dumps(original))
        with self.assertRaisesRegex(ValueError, "missing or invalid"):
            cost["read"](self.result)


if __name__ == "__main__":
    unittest.main()
