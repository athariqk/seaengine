"""Shared logging for build scripts.

Emits MSBuild/VS canonical diagnostics so lines show in the output window,
and flushes eagerly so output streams live under Ninja/VS.
"""

from __future__ import annotations

import sys
from pathlib import Path

_TOOL = "build"


def setup(tool: str) -> None:
    """Call once at the start of main(). Sets the origin name and UTF-8 output."""
    global _TOOL
    _TOOL = tool
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    sys.stderr.reconfigure(encoding="utf-8", errors="replace")


def _origin(file: Path | str | None, line: int | None) -> str:
    if file is None:
        return _TOOL
    return f"{file}({line})" if line else f"{file}(1)"


def info(msg: str) -> None:
    print(f"{_TOOL} : {msg}", flush=True)


def raw(msg: str) -> None:
    """Pass-through for forwarding tool output unchanged."""
    for line in msg.splitlines():
        if line.strip():
            print(line, flush=True)


def warn(
    msg: str,
    file: Path | str | None = None,
    line: int | None = None,
    code: str = "SE0001",
) -> None:
    print(f"{_origin(file, line)} : warning {code}: {msg}", flush=True)


def error(
    msg: str,
    file: Path | str | None = None,
    line: int | None = None,
    code: str = "SE0002",
) -> None:
    print(f"{_origin(file, line)} : error {code}: {msg}", file=sys.stderr, flush=True)
