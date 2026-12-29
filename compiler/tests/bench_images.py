"""Check the fixed-image interpreter benchmark independently of its timings."""
from pathlib import Path
import subprocess
import sys
import tempfile


def main(bench: Path) -> None:
    with tempfile.TemporaryDirectory() as directory:
        def invoke(*args, status=0):
            result = subprocess.run([bench, "--check", *args], cwd=directory, timeout=120,
                                    capture_output=True, text=True)
            if result.returncode != status:
                raise RuntimeError(f"{result.args} failed ({result.returncode})\n{result.stderr}")
            return result.stdout

        dest = Path("fixed images") / "scripts"
        saved = invoke("--save-images", dest)
        images = sorted((Path(directory) / dest).glob("*.advm"))
        if not images or len(images) != len(saved.splitlines()) - 1:
            raise RuntimeError("expected one image per benchmark and optimization level")
        if saved != invoke("--load-images", dest):
            raise RuntimeError("different instruction count or budget after image reload")
        invoke("--save-images", dest, "--load-images", dest, status=2)
        images[0].unlink()
        invoke("--load-images", dest, status=1)


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
