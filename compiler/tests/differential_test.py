"""Exercise the differential runner without requiring a native toolchain."""
from contextlib import closing, redirect_stderr, redirect_stdout
from io import StringIO
import json
import shlex
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import unittest
from unittest.mock import patch

import differential as diff
from native_cache import Oracle, fingerprint


class RunnerTests(unittest.TestCase):
    def test_default_jobs(self):
        for count in (1, 2, 16):
            with patch.object(diff.os, "sched_getaffinity", return_value=range(count), create=True):
                self.assertEqual(diff.default_jobs(), min(4, count))
        with patch.object(diff.os, "sched_getaffinity", side_effect=OSError, create=True), \
                patch.object(diff.os, "cpu_count", return_value=None):
            self.assertEqual(diff.default_jobs(), 1)

    def test_ordered_window(self):
        # Make the first job wait for a later job. No sleeps or assumptions about
        # thread startup times, and never exhaust the input on early exit.
        ready = threading.Event()
        produced = []

        def cases():
            for i in range(100):
                produced.append(i)
                yield diff.Fixture(str(i), Path(str(i)), "c++17")

        def worker(case):
            if case.name == "0":
                self.assertTrue(ready.wait(timeout=5))
            elif case.name == "1":
                ready.set()
            return diff.Result(case)

        with closing(diff.ordered(cases(), worker, 2)) as results:
            self.assertEqual([next(results).case.name for _ in range(3)], ["0", "1", "2"])
        self.assertLess(len(produced), 100)

    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.corpus = Path(directory.name)
        self.drivers = []
        self.native_variants = []

    def fixture(self, suite, name):
        path = self.corpus / suite / name
        path.parent.mkdir(exist_ok=True)
        path.write_text("#include <array>\nint main() {return 3;}\n", encoding="utf-8")

    def command(self, args, *, timeout, **kwargs):
        """Return the seed oracle or the source length. Never share outputs."""
        self.assertEqual(timeout, 9)
        tool = args[0]
        if "-fsyntax-only" in args:
            unsupported = tool == "older" or (
                getattr(self, "no_explicit", False) and Path(args[-1]).name == "explicit_support.cpp")
            return subprocess.CompletedProcess(args, int(unsupported))
        if len(args) == 1:
            return subprocess.CompletedProcess(args, 0, Path(tool).read_text(encoding="ascii"))
        if "-c" in args:
            self.drivers.append(tool)
            Path(args[-1]).write_text(tool, encoding="ascii")
            return subprocess.CompletedProcess(args, 0, "")
        native = tool in ("cc", "older")
        source = Path(args[-4] if native else next(x for x in args if x.endswith(".cpp")))
        text = source.read_text(encoding="utf-8")
        value = str(len(text))
        if source.stem.startswith("generated_"):
            value = str(diff.generated_program(int(source.stem.split("_")[1]))[1])
        if native:
            self.native_variants.append((source.name, tool, "-nostdinc++" in args))
            self.assertEqual(Path(args[-3]).read_text(encoding="ascii"), tool)
            self.assertIn("-fsanitize=undefined", args)
            if source.name == "slow.cpp":
                raise subprocess.TimeoutExpired(args, timeout)
            if source.parent.name == "expected" and tool == "older":
                self.assertIn("-nostdinc++", args)
        if "-o" in args:
            payload = value if native else args[1] + value
            if tool == "peer" and source.name == "generated_17.cpp" and args[1] == "-O1":
                payload += "!"
            with Path(args[args.index("-o") + 1]).open("x", encoding="ascii") as out:
                out.write(payload)
        return subprocess.CompletedProcess(args, 0, value)

    def invoke(self, jobs, *opts):
        self.drivers.clear()
        suites = [] if "--case" in opts else ["--suite", "all"]
        args = ["differential", "--jobs", str(jobs), *suites, "--generated", "0",
                "--verbose", "--ubsan", "--timeout", "9", "--cxx", "cc", "--cxx", "cc", *opts]
        out, err = StringIO(), StringIO()
        with patch.object(sys, "argv", args), patch.object(diff, "CORPUS", self.corpus), \
                patch.object(diff, "SUITES", sorted(p.name for p in self.corpus.iterdir())), \
                patch.object(diff.shutil, "which", return_value="available"), \
                patch.object(subprocess, "run", self.command), redirect_stdout(out), redirect_stderr(err):
            status = diff.main()
        return status, out.getvalue(), err.getvalue()

    def test_serial_equivalence(self):
        for suite in ("basic", "expected", "allocator"):
            self.fixture(suite, "example.cpp")
        opts = ["--check-headers", "--cxx", "older", "--seed", "0x40", "--generated", "4"]
        serial = self.invoke(1, *opts, "--compare-advcc", "peer")
        concurrent = self.invoke(3, *opts, "--peer-advcc", "peer")
        self.assertEqual(serial, concurrent)
        status, out, err = concurrent
        self.assertEqual(status, 0, err)
        self.assertEqual(self.drivers, ["cc", "older"])
        self.assertIn("PASS generated_67.cpp", out)
        self.assertIn("2 cases also compiled", out)
        self.assertIn("7/7 cases passed", out)
        self.assertIn("older: native std::expected unavailable", out)

    def test_explicit_parameter_capability(self):
        self.fixture("cpp23", "explicit_object.cpp")
        self.fixture("cpp23", "unrelated.cpp")
        status, out, err = self.invoke(1, "--cxx", "older")
        self.assertEqual(status, 0, err)
        self.assertIn("SKIP native cpp23/explicit_object.cpp: older", out)
        self.assertNotIn("SKIP native cpp23/unrelated.cpp", out)
        self.assertNotIn("VM levels only", out)

        self.no_explicit = True
        status, out, err = self.invoke(1, "--check-headers")
        self.assertEqual(status, 0, err)
        self.assertIn("VM levels only, no native oracle: 1", out)
        self.assertIn("1 cases also compiled", out)
        self.assertIn("2/2 cases passed", out)
        status, out, err = self.invoke(1, "--native-only")
        self.assertEqual(status, 0, err)
        self.assertIn("Skipped without a compatible native compiler: 1", out)
        self.assertIn("1/1 cases passed", out)
        (self.corpus / "cpp23/unrelated.cpp").unlink()
        status, out, _ = self.invoke(1, "--native-only")
        self.assertEqual(status, 1)
        self.assertIn("0/0 cases passed", out)

    def test_alias_ctad_excludes_only_the_unsupported_header_variant(self):
        self.fixture("vector", "alias_deduction.cpp")
        self.fixture("tree", "other.cpp")
        status, out, err = self.invoke(1, "--check-headers", "--cxx", "older")
        self.assertEqual(status, 0, err)
        self.assertIn("SKIP script headers vector/alias_deduction.cpp (alias CTAD): older", out)
        self.assertNotIn("SKIP native", out)
        self.assertNotIn("VM levels only", out)
        self.assertIn(("alias_deduction.cpp", "cc", True), self.native_variants)
        self.assertIn(("alias_deduction.cpp", "older", False), self.native_variants)
        self.assertNotIn(("alias_deduction.cpp", "older", True), self.native_variants)
        self.assertIn(("other.cpp", "older", True), self.native_variants)

    def test_alias_syntax_in_source_requires_a_capable_compiler(self):
        self.fixture("modern", "alias_deduction_pair.cpp")
        self.fixture("modern", "unrelated.cpp")
        status, out, err = self.invoke(1, "--cxx", "older")
        self.assertEqual(status, 0, err)
        self.assertIn("SKIP native modern/alias_deduction_pair.cpp: older", out)
        self.assertNotIn("VM levels only", out)
        self.assertIn(("alias_deduction_pair.cpp", "cc", False), self.native_variants)
        self.assertNotIn(("alias_deduction_pair.cpp", "older", False), self.native_variants)
        self.assertIn(("unrelated.cpp", "older", False), self.native_variants)

    def test_fixed_cases_keep_suite_options(self):
        self.fixture("adapters", "guides.cpp")
        self.fixture("adapters", "slow.cpp")
        self.fixture("range_reductions", "sum.cpp")
        status, out, err = self.invoke(2, "--case", "adapters/guides.cpp", "--case", "adapters/guides.cpp",
                                       "--case", "range_reductions/sum.cpp")
        self.assertEqual(status, 0, err)
        self.assertIn("2/2 cases passed", out)
        self.assertNotIn("slow.cpp", out)
        with patch.object(diff, "CORPUS", self.corpus):
            cases = list(diff.fixtures(["adapters", "range_reductions"], self.corpus, 0, 0))
        self.assertEqual(len(cases), 3)
        for case in cases:
            self.assertEqual(case.standard, "c++20" if case.name.endswith("/slow.cpp") else "c++23")
            self.assertEqual(diff.vm_flags(case)[1], ["-lnew"])
        for bad in ("adapters/missing.cpp", "adapters/../adapters/guides.cpp", "/guides.cpp"):
            with self.assertRaises(SystemExit):
                self.invoke(1, "--case", bad)

    def test_native_cache_dependencies(self):
        source = self.corpus / "main.cpp"
        header = self.corpus / "header #1$.hpp"
        dep = self.corpus / "main.d"
        source.write_text("int main() { return 0; }")
        header.write_text("one")
        prefix = shlex.quote(str(self.corpus))
        dep.write_text(f"advcc_oracle: {prefix}/main.cpp \\\n {prefix}/header\\ \\#1$$.hpp\n")

        def oracle(key="a", opt="-O2"):
            return Oracle(self.corpus, key, "main.cpp", source, [opt])

        oracle().write(dep, 0)
        self.assertEqual(oracle().read(), 0)
        self.assertIsNone(oracle(key="b").read())
        self.assertIsNone(oracle(opt="-O0").read())
        source.write_text("int main() { return 1; }")
        self.assertIsNone(oracle().read())
        oracle().write(dep, -1)
        self.assertEqual(oracle().read(), -1)
        header.write_text("two")
        self.assertIsNone(oracle().read())
        oracle().write(dep, -2)
        header.unlink()
        self.assertIsNone(oracle().read())
        oracle().file.write_text("{")
        self.assertIsNone(oracle().read())

    def test_device_outputs(self):
        self.fixture("basic", "a.cpp")
        path = self.corpus / "basic/a.cpp"
        results = self.corpus / "arm.json"

        def run(value, **metadata):
            record = {"source": fingerprint(path), "value": value}
            results.write_text(json.dumps({"schema": 1, "cases": {"basic/a.cpp": record}, **metadata}))
            return self.invoke(1, "--device-results", str(results))

        self.assertEqual(run(path.stat().st_size)[0], 0)
        self.assertIn("Linux/Wine", run(path.stat().st_size, targets=["Linux", "Wine"])[1])
        self.assertIn("invalid target list", run(-1, targets=[])[2])
        self.assertIn("Android disagrees", run(-1)[2])
        path.write_text("int main() {return 1;}")
        self.assertIn("stale Android", self.invoke(1, "--device-results", str(results))[2])

    def test_device_seed_replay(self):
        self.fixture("basic", "a.cpp")
        report = self.corpus / "arm.json"
        with tempfile.TemporaryDirectory() as directory, patch.object(diff, "CORPUS", self.corpus):
            cases = {f.name: {"source": fingerprint(f.path),
                              "value": f.expected if f.expected is not None else len(f.path.read_text())}
                     for f in diff.fixtures(["basic"], Path(directory), 18, 2)}
        report.write_text(json.dumps({"schema": 1, "cases": cases}))
        options = ("--device-results", str(report), "--generated", "2")
        status, out, _ = self.invoke(1, *options, "--seed", "0x12")
        self.assertEqual(status, 0)
        self.assertIn("3/3 cases passed", out)
        self.assertIn("generated_20.cpp", self.invoke(1, *options, "--seed", "19")[2])

    def test_agreement_does_not_hide_failed_assertions(self):
        for suite in diff.ASSERTION_SUITES:
            self.fixture(suite, "example.cpp")
        status, out, err = self.invoke(1, "--keep-going")
        self.assertEqual(status, 1)
        self.assertEqual(err.count("failed an upstream assertion"), len(diff.ASSERTION_SUITES))
        self.assertIn("0/", out)

    def test_fail_fast_and_keep_going(self):
        for name in ("a.cpp", "slow.cpp", "z.cpp"):
            self.fixture("basic", name)
        opts = ["--peer-advcc", "peer", "--seed", "17", "--generated", "2"]
        status, out, err = self.invoke(4, *opts)
        self.assertEqual(status, 1)
        self.assertIn("1/2 cases passed", out)
        self.assertIn("FAIL basic/slow.cpp", err)
        self.assertIn("timed out", err)
        self.assertNotIn("generated_", err)
        status, out, err = self.invoke(4, *opts, "--keep-going")
        self.assertEqual(status, 1)
        self.assertIn("3/5 cases passed", out)
        self.assertLess(err.index("FAIL basic/slow.cpp"), err.index("FAIL generated_17.cpp"))
        self.assertIn("-O1 ADVM differs at byte", err)
        self.assertIn(diff.generate(17), err)
        self.assertIn("PASS generated_18.cpp", out)

    def test_native_only_and_invalid_options(self):
        self.fixture("basic", "test.cpp")
        status, out, err = self.invoke(2, "--native-only")
        self.assertEqual(status, 0, err)
        self.assertIn("native-only", out)
        self.assertNotIn("advcc -O0", out)
        for args in [(0,), (2, "--timeout", "nan"), (2, "--native-only", "--peer-advcc", "peer")]:
            with self.subTest(args=args), self.assertRaises(SystemExit) as caught:
                self.invoke(*args)
            self.assertEqual(caught.exception.code, 2)


if __name__ == "__main__":
    unittest.main()
