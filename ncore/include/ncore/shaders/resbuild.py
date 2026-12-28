import os
import shutil
import subprocess
import tempfile
import re
from pathlib import Path

import buildlog

SOURCE_FILES: list[str] = [
    "common.slang",
    "utils.slang",
    "canvas.slang",
    "spatial.slang",
    "ncore.slang",
]

_EMIT_ARGS: tuple[str, ...] = ("-emit-ir",)
_EXTRA_ARGS: tuple[str, ...] = ("-matrix-layout-column-major",)


def _slangc() -> str:
    exe = os.environ.get("SLANGC") or shutil.which("slangc")
    if not exe:
        raise RuntimeError("slangc not found; set SLANGC or add it to PATH")
    return exe


def _read_depfile(path: Path) -> list[Path]:
    """Parse Make-style 'output: dep dep ...' lines."""
    deps: list[Path] = []
    for line in path.read_text(encoding="utf-8").splitlines():
        parts = re.split(r":\s", line, maxsplit=1)
        if len(parts) != 2:
            continue
        for token in re.findall(r"(?:\\[ :#\\]|\S)+", parts[1]):
            dep = Path(re.sub(r"\\([ :#\\])", r"\1", token))
            if not dep.is_file():
                raise RuntimeError(f"bad path in depfile: {dep}")
            deps.append(dep)
    if not deps:
        raise RuntimeError(f"no dependencies found in {path}")
    return deps


# invokes slangc for ncore.slang, returns the compiled IR bytes
def build(source: Path, target: Path) -> tuple[bytes, list[Path]]:
    include_dirs = [source.parent]

    with tempfile.TemporaryDirectory(prefix="ncore_slang_") as tmp:
        out = Path(tmp) / f"{source.stem}.slang-module"
        dep = Path(tmp) / "deps.d"
        cmd: list[str] = [
            _slangc(),
            str(source),
            *_EMIT_ARGS,
            "-o",
            str(out),
            *[f"-I{d}" for d in include_dirs],
            *_EXTRA_ARGS,
            "-depfile",
            str(dep),
        ]
        proc = subprocess.run(cmd, capture_output=True, text=True)

        buildlog.raw(proc.stdout + proc.stderr)

        if proc.returncode != 0:
            raise RuntimeError(
                f"slangc failed for {source}\n{proc.stdout}{proc.stderr}".rstrip()
            )
        if not out.is_file():
            raise RuntimeError(f"slangc produced no output for {source}")
        return out.read_bytes(), _read_depfile(dep)
