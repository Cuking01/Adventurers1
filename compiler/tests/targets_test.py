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


if __name__ == "__main__":
    unittest.main()
