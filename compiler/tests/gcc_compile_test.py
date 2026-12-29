"""Check the upstream compile/diagnostic harness without a GCC checkout."""
from contextlib import redirect_stderr
import hashlib
from io import StringIO
from pathlib import Path
import tempfile
import unittest

from gcc_cases import SOURCE_DIR, checked_bytes
from gcc_compile import ERRORS, SOURCES, check, device_results


class CompileTests(unittest.TestCase):
    negative = "cpp1z/fold12.C"
    positive = "cpp1z/fold2.C"
    diagnostic = "inputs/case0.cpp:7:18: missing fold operand\n"

    def test_manifest(self):
        self.assertLessEqual(ERRORS.keys(), SOURCES.keys())
        for digest in SOURCES.values():
            self.assertRegex(digest, r"^[0-9a-f]{64}$")

    def test_unchanged_sources(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            path = root / SOURCE_DIR / self.positive
            path.parent.mkdir(parents=True)
            data = b"// original\n"
            digests = {self.positive: hashlib.sha256(data).hexdigest()}
            path.write_bytes(data)
            self.assertEqual(checked_bytes(root, self.positive, digests), data)
            path.write_bytes(data.replace(b"\n", b"\r\n"))
            with self.assertRaisesRegex(ValueError, "unchanged"):
                checked_bytes(root, self.positive, digests)

    def test_first_error(self):
        for native in (False, True):
            log = "case0.cpp:7:17: error: expected expression\n" if native else self.diagnostic
            args = dict(native=native, source="case0.cpp")
            check(self.negative, 1, log, **args)
            for code in (0, 2, 124, 139, -11):
                with self.assertRaises(RuntimeError):
                    check(self.negative, code, log, **args)
            for bad in ("", log.replace("case0", "case1"), log.replace(":7:", ":2:"),
                        "other.h:1:2: error: unrelated\n" + log):
                with self.assertRaises(RuntimeError):
                    check(self.negative, 1, bad, **args)
        with self.assertRaises(RuntimeError):
            check(self.negative, 1, "case0.cpp:7:18: unrelated", native=False, source="case0.cpp")

    def test_android_results(self):
        paths = {self.negative: Path("case0.cpp"), self.positive: Path("case1.cpp")}
        first = "ADVCC_RESULT 0 1\n" + self.diagnostic
        second = "ADVCC_RESULT 1 0\n\n"
        end = "ADVCC_END\n"
        self.assertEqual(device_results(paths, first + second + end), 0)
        with redirect_stderr(StringIO()):
            self.assertEqual(device_results(paths, first + second.replace("1 0", "1 120") + end), 1)
        for reply in (first, first + second, first + end, second + first + end,
                      first + first + end, first + second + end + "partial"):
            with self.assertRaises(RuntimeError):
                device_results(paths, reply)


if __name__ == "__main__":
    unittest.main()
