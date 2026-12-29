"""Check the target runner without starting device or compiler processes."""
from contextlib import redirect_stderr, redirect_stdout
from io import StringIO
from pathlib import Path
import runpy
import subprocess
from types import SimpleNamespace
import unittest

runner = runpy.run_path(str(Path(__file__).resolve().parents[2] / "tools/test-advcc-targets.py"))


class TargetTests(unittest.TestCase):
    def setUp(self):
        self.calls = []
        self.out = StringIO()
        self.err = StringIO()

    def invoke(self, name, *args):
        self.calls.append(name)
        if name == "advcc_licm_test":
            raise RuntimeError("cost comparison")
        if name == "advcc_memory_test":
            raise subprocess.TimeoutExpired(name, 3)
        if name == "advcc":
            raise OSError("CLI unavailable")

    def check(self, tests, *, keep=True, skip=False):
        options = SimpleNamespace(tests=tests, keep_going=keep, skip_cli=skip)
        with redirect_stderr(self.err), redirect_stdout(self.out):
            runner["check"]("tablet", self.invoke, None, Path(), options)

    def test_stop_immediately_by_default(self):
        with self.assertRaisesRegex(RuntimeError, "cost comparison"):
            self.check(["licm", "host"], keep=False)
        self.assertEqual(self.calls, ["advcc_licm_test"])

    def test_independent_units_then_cli(self):
        with self.assertRaisesRegex(RuntimeError, "tablet failed 3 suites: licm, memory, cli"):
            self.check(["licm", "memory", "host"])
        self.assertEqual(self.calls, ["advcc_licm_test", "advcc_memory_test", "advcc_host", "advcc"])
        self.assertEqual(self.out.getvalue(), "tablet: host passed\n")
        self.assertIn("cost comparison", self.err.getvalue())
        self.assertIn("timed out", self.err.getvalue())
        self.assertIn("CLI unavailable", self.err.getvalue())

    def test_success_with_no_cli(self):
        self.check(["bench", "ir"], skip=True)
        self.assertEqual(self.calls, ["advcc_bench", "advcc_ir_test"])
        self.assertEqual(self.err.getvalue(), "")


class ManagedTests(unittest.TestCase):
    def setUp(self):
        self.checks = [runner["ManagedCheck"]("x.ts", "case-0.o", f"x -O2 gc{width}", [], [], ["7", "-8"])
                       for width in (16, 32)]
        self.stats = ["7", "-8", "instructions 40, functions 3, globals 2",
                      "initialization cost 9/20", "decision cost 5/10", "decision cost 8/10"]

    def test_uses_one_object_and_two_images(self):
        first, last = self.checks
        lines = ["a" * 64 + "  case-0.o", first.tag, "b" * 64 + "  output.advm", *self.stats,
                 last.tag, "c" * 64 + "  output.advm", *self.stats, "stress check"]
        records = iter(lines)
        result = runner["read_managed"](self.checks, records)
        self.assertEqual(result[first.tag]["advo"], result[last.tag]["advo"])
        self.assertNotEqual(result[first.tag]["advm"], result[last.tag]["advm"])
        self.assertEqual(result[first.tag]["initialization"], 9)
        self.assertEqual(result[first.tag]["decisions"], [5, 8])
        self.assertEqual(next(records), "stress check")
        with self.assertRaisesRegex(RuntimeError, "digest"):
            runner["read_managed"](self.checks, iter(lines[1:]))
        with self.assertRaisesRegex(RuntimeError, "decision"):
            runner["read_managed"](self.checks, iter(lines[:-2]))

    def test_costs_are_ordered_and_bounded(self):
        for line in ("decision cost 21/20", "initialization cost 3/20", "decision cost -2/20"):
            with self.subTest(line=line), self.assertRaisesRegex(RuntimeError, "decision"):
                runner["execution_metrics"]("example", [*self.stats[:-1], line], ["7", "-8"])

    def test_same_total_fee_is_not_enough(self):
        row = runner["execution_metrics"]("test", self.stats, ["7", "-8"])
        runner["compare_managed"]("peer", {"test": row}, {"test": row})
        with self.assertRaisesRegex(RuntimeError, "test: decisions differ"):
            runner["compare_managed"]("peer", {"test": row}, {"test": dict(row, decisions=[8, 5])})
        with self.assertRaisesRegex(RuntimeError, "case list"):
            runner["compare_managed"]("peer", {"test": row}, {})

    def test_reports_all_fields_and_counts_distinct_programs(self):
        reference = {f"{case} -O{level} gc{width}": {"advo": "A", "advm": "B", "decisions": [5]}
                     for case in ("a", "b", "c") for level in range(3) for width in (16, 32)}
        actual = {tag: dict(row, advo="changed") for tag, row in reference.items()}
        actual["c -O2 gc32"]["decisions"] = [6]
        with self.assertRaisesRegex(RuntimeError, "advo=3, decisions=1") as error:
            runner["compare_managed"]("android", reference, actual)
        self.assertLessEqual(len(str(error.exception).splitlines()), 13)


if __name__ == "__main__":
    unittest.main()
