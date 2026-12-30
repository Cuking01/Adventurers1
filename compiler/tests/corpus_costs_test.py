"""Host-only checks of the batch result reader, without an Android connection."""
from contextlib import redirect_stderr, redirect_stdout
from copy import deepcopy
import io
import json
from pathlib import Path
import runpy
import tarfile
import tempfile
import differential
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
        self.cases = [differential.Fixture(n, Path(n), "c++17") for n in ("basic/a.cpp", "basic/b.cpp")]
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

    def test_stateful_costs_and_levels(self):
        levels = [dict(instructions=20, max_slots=7, init_cost=1, decision_costs=v)
                  for v in ([5, 6, 7], [4, 4, 4], [1, 7, 2])]
        data = dict(schema=cost["STRATEGIES"], turns=3, stack=4096,
                    cases={"7": dict(source="3" * 64, levels=levels, results=[2, 5, 1])})
        self.result.write_text(json.dumps(data))
        old = cost["read"](self.result)
        output = io.StringIO()
        with redirect_stdout(output):
            self.assertTrue(cost["report"](old, None, ["7"], 2, [1, 2]))
        # The total drops from 12 to 10, yet a single turn costs more.
        self.assertIn("peak_decision", output.getvalue())
        self.assertIn("+3 7 (4 -> 7)", output.getvalue())
        self.assertIn("+3 7 at decision 1 (4 -> 7)", output.getvalue())
        self.assertEqual(cost["matching"](old, old, False, False), ["7"])
        new = deepcopy(old)
        new["cases"]["7"]["levels"][2]["decision_costs"].reverse()
        with redirect_stdout(io.StringIO()):
            self.assertTrue(cost["report"](new, old, ["7"], 0))
        new["cases"]["7"]["results"] = [5, 2, 1]
        with self.assertRaisesRegex(ValueError, "decision 0"):
            cost["matching"](old, new, True, False)
        with self.assertRaisesRegex(ValueError, "stack or decision count"):
            cost["matching"](old, dict(old, turns=2), True, True)
        with self.assertRaisesRegex(ValueError, "single-call"):
            cost["matching"](old, self.capture(), False, True)
        levels[0]["decision_costs"] = [True, 2, 3]
        self.result.write_text(json.dumps(data))
        with self.assertRaisesRegex(ValueError, "invalid decision costs"):
            cost["read"](self.result)


class ManagedCosts(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        (self.root / "libgc16.a").write_bytes(b"small")
        (self.root / "libgc32.a").write_bytes(b"wide")
        (self.root / "shared.ts").write_text("export const x = 42;")
        (self.root / "sample.ts").write_text('import {x} from "./shared";')
        self.checks = [
            targets["ManagedCheck"]("sample.ts", "case-2.o", f"sample -O{i} gc{width}",
                                    [f"-O{i}", "case-2.o", f"-lgc{width}"],
                                    ["--arg", "42"], ["12", "-3"])
            for i in range(3) for width in (16, 32)]
        images = {c.tag: dict(advo="0" * 64, advm="1" * 64, instructions=37, globals=4, functions=3,
                              initialization=5, decisions=[10, 2], results=c.expected)
                  for c in self.checks}
        self.report = dict(schema=1, images=images)

    def read(self, profile=True):
        path = self.root / "result.json"
        fields = targets["managed_profile"](self.root, self.checks) if profile else {}
        targets["write_report"](path, dict(self.report, **fields))
        return cost["read"](path)

    def test_fixture_identity(self):
        old = self.read()
        self.checks = [c._replace(obj="case-3.o", link=[c.link[0], "case-3.o", c.link[2]])
                       for c in self.checks]
        self.assertEqual(self.read(), old)
        for path in ("libgc32.a", "shared.ts"):
            with self.subTest(path=path):
                (self.root / path).write_bytes(b"changed")
                with self.assertRaisesRegex(ValueError, "support"):
                    cost["matching"](old, self.read(), False, False)
                with redirect_stderr(io.StringIO()):
                    self.assertEqual(cost["matching"](old, self.read(), False, True), ["sample"])
                old = self.read()
        self.checks[1] = self.checks[1]._replace(execute=["--arg", "43"])
        with self.assertRaisesRegex(ValueError, "runtime profile"):
            cost["matching"](old, self.read(), True, True)

    def test_compare_per_turn_and_collector(self):
        baseline = self.read()
        self.report["images"]["sample -O2 gc32"]["decisions"] = [7, 3]
        now = self.read()
        names = cost["matching"](baseline, now, False, False)
        output = io.StringIO()
        with redirect_stdout(output):
            self.assertTrue(cost["report"](now, baseline, names, 1))
        self.assertRegex(output.getvalue(), "gc32 -O2 total_cost +17 -> +15")
        self.assertIn("gc16 -O2 individual decisions   improved 0   regressed 0", output.getvalue())
        self.assertIn("+1 sample at decision 1 (2 -> 3)", output.getvalue())
        with redirect_stdout(io.StringIO()):
            self.assertTrue(cost["report"](now, None, names, 1, (1, 2)))
        for row in self.report["images"].values():
            row["results"] = ["12", "3"]
        with self.assertRaisesRegex(ValueError, "decision 1"):
            cost["matching"](baseline, self.read(), False, True)

    def test_legacy_requires_matching_object(self):
        old = self.read(False)
        with self.assertRaisesRegex(ValueError, "lack hashes"):
            cost["matching"](old, self.read(), False, False)
        with redirect_stderr(io.StringIO()):
            self.assertEqual(cost["matching"](old, self.read(), False, True), ["sample"])
            for row in self.report["images"].values():
                row["advo"] = "f" * 64
            with self.assertRaisesRegex(ValueError, "no matching"):
                cost["matching"](old, self.read(), False, True)

    def test_incomplete_or_invalid_data(self):
        images = self.report["images"]
        tag = "sample -O0 gc16"
        original = images[tag]
        for field, value in (("decisions", [10]), ("decisions", [True, 0]),
                             ("results", ["12", "7"]), ("advo", "f" * 64),
                             ("advm", None), ("functions", -1)):
            images[tag] = dict(original, **{field: value})
            with self.subTest(field=field, value=value), self.assertRaises(ValueError):
                self.read()
        del images[tag]
        with self.assertRaisesRegex(ValueError, "missing TS image"):
            self.read()


if __name__ == "__main__":
    unittest.main()
