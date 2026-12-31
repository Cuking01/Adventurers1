"""Check the target runner without starting device or compiler processes."""
from contextlib import nullcontext, redirect_stderr, redirect_stdout
import hashlib
from io import StringIO
import json
import os
from pathlib import Path
import re
import runpy
import subprocess
import sys
import tarfile
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import cpp_diagnostics
import float_differential as fp
import strategy_device

runner = runpy.run_path(str(Path(__file__).resolve().parents[2] / "tools/test-advcc-targets.py"))


class CorpusTests(unittest.TestCase):
    def test_ts_system_stages_both_archives_with_or_without_cli(self):
        with tempfile.TemporaryDirectory() as directory:
            build = Path(directory)
            (build / "lib").mkdir()
            for tool in ("advcc", "advtsc"):
                (build / tool).touch()
            for archive in ("libgc16.a", "libgc32.a", "libnew.a"):
                (build / "lib" / archive).write_text(archive)

            def stage(_, names, tmp, fixtures):
                binary, *libraries = runner["command"]("ts_system")
                self.assertIn(binary, names)
                self.assertEqual(libraries, ["libgc16.a", "libgc32.a"])
                for library in libraries:
                    self.assertIn(tmp / library, fixtures)
                    self.assertEqual((tmp / library).read_text(), library)
                return nullcontext((None, None))

            for flags in ([], ["--skip-cli"]):
                args = ["runner", "--android-only", "--android-dir", directory, "--tests", "ts_system", *flags]
                with patch.object(sys, "argv", args), patch.dict(
                    runner["main"].__globals__, android=stage, check=lambda *args: None
                ):
                    runner["main"]()

    def test_continue_after_failure_is_opt_in_for_batches(self):
        for artifacts in (False, True):
            for keep in (False, True):
                with self.subTest(artifacts=artifacts, keep=keep), tempfile.TemporaryDirectory() as directory:
                    tmp = Path(directory)
                    _, files, _ = runner["prepare_corpus"](tmp, tmp, ["basic"], True, artifacts,
                                                            keep_going=keep)
                    script = files[1].read_text(encoding="utf-8")
                    self.assertEqual("--keep-going" in script, keep)
                    self.assertEqual("--artifacts" in script, artifacts)

    def test_three_matching_wrong_results_still_fail(self):
        diff = runner["corpus_module"]()
        source, expected = diff.generated_program(17)
        case = diff.Fixture("generated_17.cpp", Path("generated_17.cpp"), "c++17", expected)
        self.assertEqual(source, diff.generate(17))
        with self.assertRaisesRegex(RuntimeError, "generated_17.cpp.*from Python"):
            runner["check_corpus"](Path(), [case], [str(expected + 1)] * 3, False, None)

    def test_generated_sources_and_hashes(self):
        diff = runner["corpus_module"]()
        for batch in (False, True):
            with self.subTest(batch=batch), tempfile.TemporaryDirectory() as directory:
                tmp = Path(directory)
                _, files, cases = runner["prepare_corpus"](tmp, tmp, ["basic"], batch,
                                                          seed=8191, generated=2)
                checked = {c.name: {} for c in cases}
                runner["describe_inputs"](files[0], checked, batch)
                with tarfile.open(files[0]) as archive:
                    listing = archive.extractfile("cases.txt").read() if batch else files[1].read_bytes()
                    for seed in (8191, 8192):
                        name = f"generated_{seed}.cpp"
                        path = "corpus/" + name
                        data = diff.generate(seed).encode()
                        self.assertEqual(archive.extractfile(path).read(), data)
                        self.assertIn(path.encode(), listing)
                        self.assertEqual(checked[name]["source"], hashlib.sha256(data).hexdigest())
                        if batch:
                            self.assertEqual((checked[name]["stack_words"], checked[name]["new"]), (0, False))


class StrategyTests(unittest.TestCase):
    def setUp(self):
        self.rows = ["-1 27 9 1 10", "-9223372036854775808 27 9 1 11"] * 3
        self.program = "unsigned long long decide() {return 1;}"

    def test_order_and_unsigned_results(self):
        self.rows[-1] = "-9223372036854775808 27 9 1 8"
        entry = strategy_device.record(7, self.program, 2, self.rows)
        self.assertEqual(entry["results"], [(1 << 64) - 1, 1 << 63])
        self.assertEqual(entry["levels"][2]["decision_costs"], [10, 8])
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "report.json"
            report = dict(schema=strategy_device.FORMAT, turns=2, stack=strategy_device.STACK,
                          cases={"7": entry})
            path.write_text(json.dumps(report))
            with self.assertRaisesRegex(RuntimeError, "inputs"):
                strategy_device.read(path, 3)
            cases = strategy_device.read(path, 2)
            self.assertEqual(strategy_device.replay(cases, 7, self.program, 2), entry["results"])
            with self.assertRaisesRegex(RuntimeError, "stale"):
                strategy_device.replay(cases, 7, self.program + " ", 2)
            cases["7"]["results"][0] = True
            with self.assertRaisesRegex(RuntimeError, "malformed"):
                strategy_device.replay(cases, 7, self.program, 2)

    def test_mismatches_and_truncation(self):
        with self.assertRaisesRegex(RuntimeError, "incomplete Python"):
            strategy_device.record(7, self.program, 2, self.rows, [1])
        with self.assertRaisesRegex(RuntimeError, "turn 1.*Python"):
            strategy_device.record(7, self.program, 2, self.rows, [(1 << 64) - 1, 0])
        for last, message in (("0 27 9 1 11", "turn 1.*-O2"),
                              ("-9223372036854775808 21 9 1 11", "layout"),
                              ("9223372036854775808 27 9 1 11", "signed word"),
                              ("1 2 3", "invalid -O2")):
            with self.subTest(last=last), self.assertRaisesRegex(RuntimeError, message):
                strategy_device.record(7, self.program, 2, self.rows[:-1] + [last])
        with self.assertRaisesRegex(RuntimeError, "expected 6 rows"):
            strategy_device.record(7, self.program, 2, self.rows[:-1])

    def test_binary64_reference(self):
        for seed in range(0xAD00, 0xAD80, 8):
            self.assertCountEqual([op for i in range(seed, seed + 8) for op in fp.operations(i)], fp.OPS)
        self.assertEqual(fp.reference(0, 1), [0])  # separate multiply and subtract
        self.assertEqual(fp.bits(fp.away(-0.25)), 1 << 63)
        self.assertEqual(fp.bits(fp.away(-0.5)), fp.bits(-1.0))
        self.assertEqual(fp.bits(fp.away(fp.value(fp.bits(0.5) - 1))), 0)

    def test_bundle(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "inputs.tar"
            strategy_device.pack(path, {70: self.program, 71: self.program + "\n"})
            with tarfile.open(path) as archive:
                self.assertEqual(archive.extractfile("strategy_71.cpp").read(), self.program.encode() + b"\n")
                self.assertEqual(archive.extractfile("cases.txt").read(),
                                 b"4096 0 strategy_70.cpp\n4096 0 strategy_71.cpp\n")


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

    def test_wine_does_not_wait_for_service_pipes(self):
        with tempfile.TemporaryDirectory() as directory, patch.dict(os.environ, WINE=sys.executable):
            tmp = Path(directory)
            # A Wine service can keep either handle open after the tested
            # process exits. Check the handles without starting a daemon.
            (tmp / "probe.exe").write_text(
                "import os, stat, sys\n"
                "assert all(stat.S_ISREG(os.fstat(fd).st_mode) for fd in (1, 2))\n"
                "os.write(1, b'42\\r\\n')\n"
                "os.write(2, b'cost 5\\r\\n')\n"
                "sys.exit(int(sys.argv[1]))\n")
            run = runner["windows"](tmp, ["probe"], tmp, None)
            self.assertEqual(run("probe", "0"), "42\n")
            self.assertEqual(run("probe", "0", stats=True), "42\ncost 5\n")
            with self.assertRaisesRegex(RuntimeError, r"(?s)exited 3.*42.*cost 5"):
                run("probe", "3")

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


class RejectionTests(unittest.TestCase):
    def test_shared_manifest(self):
        seen = {}
        for source, case, message in cpp_diagnostics.rejection_cases():
            self.assertTrue(message)
            self.assertNotIn(case, seen.setdefault(source, set()))
            seen[source].add(case)
        self.assertTrue(seen)
        corpus = Path(__file__).resolve().parent / "corpus"
        self.assertEqual(set(seen), {path for path in corpus.glob("*/*.cpp")
                                     if b"REJECT_CASE" in path.read_bytes()})
        for source, selected in seen.items():
            conditions = re.findall(r"REJECT_CASE\s*[!=]=\s*(\d+)", source.read_text(encoding="utf-8"))
            self.assertEqual(selected, set(map(int, conditions)), source)

    def test_diagnostic_and_exit_status_both_matter(self):
        cases = [(Path("variant/bounds.cpp"), 15, "operator<"),
                 (Path("tuple/bounds.cpp"), 1, "index out of range")]
        fields = ["1", "no matching operator<", "1", "index out of range", ""]
        check = runner["check_rejections"]
        check(cases, fields)
        with self.assertRaisesRegex(RuntimeError, "response length"):
            check(cases, fields[:-1])
        with self.assertRaisesRegex(RuntimeError, "variant/bounds.cpp REJECT_CASE=15"):
            check(cases, ["0", *fields[1:]])
        with self.assertRaisesRegex(RuntimeError, "2 unexpected diagnostics"):
            check(cases, ["139", fields[1], "1", "another failure", ""])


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
