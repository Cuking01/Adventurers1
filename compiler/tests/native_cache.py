"""Optional cache of integer outputs for the trusted differential fixtures.

Never execute a cached binary. Each cache entry records the actual dependency
files from the compiler (including system headers), their content and the
exact options for one compiler and one header variant.
"""
from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path
import shlex
import shutil
import tempfile


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def fingerprint(path: Path) -> str:
    # Shared filesystems can report identical timestamps for rapid,
    # same-size edits. A content check is cheaper than a stale oracle.
    return digest(path.read_bytes())


def compiler_key(command: str, version: str, target: str, driver: str) -> str:
    # PATH and include search environment affect both tool and header resolution.
    env = {k: os.environ.get(k) for k in (
        "PATH", "CPATH", "CPLUS_INCLUDE_PATH", "GCC_EXEC_PREFIX", "COMPILER_PATH",
        "LIBRARY_PATH", "LD_LIBRARY_PATH", "SDKROOT", "SOURCE_DATE_EPOCH")}
    exe = Path(shutil.which(command) or command).resolve()
    info = [command, str(exe), fingerprint(exe), version, target, driver, env]
    return digest(json.dumps(info, sort_keys=True).encode())


def dependencies(depfile: Path, source: Path) -> list[Path]:
    # -MD -MT advcc_oracle writes one Make rule. GCC/Clang quote spaces
    # and # with a backslash, and spell a literal $ as $$.
    text = depfile.read_text(encoding="utf-8").replace("\\\n", " ")
    if not text.startswith("advcc_oracle:"):
        raise ValueError("unexpected dependency record")
    paths = [Path(p.replace("$$", "$")).absolute() for p in
             shlex.split(text[len("advcc_oracle:"):])]
    if source.absolute() not in paths:
        raise ValueError("missing fixture in dependency record")
    return sorted(set(paths) - {source.absolute()})


class Oracle:
    def __init__(self, folder: Path, compiler: str, name: str, source: Path, flags: list[str]):
        self.source = source
        self.input = fingerprint(source)
        key = [1, compiler, name, self.input, flags]
        self.key = digest(json.dumps(key).encode())
        self.file = folder / (self.key + ".json")

    def read(self) -> int | None:
        try:
            record = json.loads(self.file.read_text(encoding="utf-8"))
            if record["key"] != self.key or type(record["value"]) is not int:
                return None
            for name, expected in record["headers"].items():
                if fingerprint(Path(name)) != expected:
                    return None
            return record["value"]
        except (OSError, TypeError, ValueError, KeyError, AttributeError):
            return None

    def write(self, depfile: Path, value: int) -> None:
        # A concurrent edit should never associate a result with a different source.
        if self.input != fingerprint(self.source):
            raise RuntimeError(f"fixture changed while compiling: {self.source}")
        headers = {str(p): fingerprint(p) for p in dependencies(depfile, self.source)}
        data = {"key": self.key, "value": value, "headers": headers}
        with tempfile.TemporaryDirectory(dir=self.file.parent) as directory:
            path = Path(directory) / "result.json"
            path.write_text(json.dumps(data, sort_keys=True), encoding="utf-8")
            path.replace(self.file)
