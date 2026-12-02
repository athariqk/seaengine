#!/usr/bin/env python3
"""C++ reflection codegen driver (cppreflector).

generate_reflection.py generate
    --headers-file     <target_headers.txt>
    --source-dir       <CMAKE_SOURCE_DIR>
    --gen-dir          <GEN_DIR>
    --compile-commands <compile_commands.json>
    --flags-from       <regex>
    --cppreflector     <path to cppreflector>

This runs the following:
  - filters compile_commands.json for ClangTool
  - invokes cppreflector --single-header per stale header (in parallel)
  - writes reflection_impl.cpp (#includes every *.gen.h)

Output layout under GEN_DIR:
  - Per-header *.gen.h files (with leading "ncore/", "seaengine/" and the
    following "include/" or "src/" stripped for cleanliness).
  - reflection_db/compile_commands.json (filtered DB for ClangTool)
  - reflection_impl.cpp (aggregate TU)

"""

from __future__ import annotations

import argparse
import json
import os
import re
import shlex
import subprocess
import sys
import buildlog
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

_DEFAULT_FLAGS_FROM = "ncore/src/"

_PROJECT_INCLUDE_SRC = re.compile(r"^[^/]+/(include|src)/")
_PROJECT_ROOT = re.compile(r"^[^/]+/")

_DROP_EXACT = {
    "-c",
    "-nologo",
    "/WX",
}

# Extra flags appended so ClangTool does not warn when a header is the main file.
_HEADER_PARSE_FLAGS = (
    "-w",
    "-Wno-pragma-once-outside-header",
    "-Wno-unused-macros",
    "-Wno-unused-const-variable",
    "-Wno-exit-time-destructors",
)


def strip_project_and_include_src(rel_path: str) -> str:
    """Strip `<project>/(include|src)/`, else the leading project component.

    Examples:
      ncore/include/ncore/runtime/foo.h  ->  ncore/runtime/foo.h
      ncore/src/backends/bar.h           ->  backends/bar.h
      seaengine/src/water/baz.h          ->  water/baz.h
    """
    p = rel_path.replace("\\", "/")
    stripped, n = _PROJECT_INCLUDE_SRC.subn("", p, count=1)
    if n == 0:
        stripped = _PROJECT_ROOT.sub("", p, count=1)
    return stripped


def generated_header_rel(header: str, source_dir: str) -> str:
    """Return the GEN_DIR-relative path of the *.gen.h for `header`."""
    rel = os.path.relpath(header, source_dir)
    clean = strip_project_and_include_src(rel)
    if clean.endswith(".h"):
        clean = clean[: -len(".h")] + ".gen.h"
    return clean


def parse_windows_command_line(command: str) -> list[str]:
    """Split a CreateProcess command line into argv (CommandLineToArgvW rules).

    compile_commands.json stores the raw command line, so CMake/Ninja-escaped
    definitions arrive as `-DFOO=\\"bar\\"`; the CRT unescapes that to
    `-DFOO="bar"`. shlex cannot: posix=False keeps the backslashes (breaking
    `#include IMGUI_USER_CONFIG`) and posix=True eats Windows path separators.
    """
    args: list[str] = []
    i, n = 0, len(command)
    while True:
        while i < n and command[i] in " \t":
            i += 1
        if i >= n:
            return args

        arg: list[str] = []
        in_quotes = False
        while i < n:
            ch = command[i]
            if ch in " \t" and not in_quotes:
                break
            if ch == "\\":
                start = i
                while i < n and command[i] == "\\":
                    i += 1
                count = i - start
                if i < n and command[i] == '"':
                    # 2n backslashes + quote -> n backslashes (+ quote toggle)
                    arg.append("\\" * (count // 2))
                    if count % 2:
                        arg.append('"')
                    else:
                        in_quotes = not in_quotes
                    i += 1
                else:
                    arg.append("\\" * count)
            elif ch == '"':
                if in_quotes and i + 1 < n and command[i + 1] == '"':
                    arg.append('"')  # doubled quote inside a quoted string
                    i += 2
                else:
                    in_quotes = not in_quotes
                    i += 1
            else:
                arg.append(ch)
                i += 1

        args.append("".join(arg))


def split_command(command: str) -> list[str]:
    """Split a compile_commands `command` string into argv."""
    if os.name == "nt":
        return parse_windows_command_line(command)
    return shlex.split(command, posix=True)


def _should_drop_arg(arg: str) -> str | None:
    """Return 'stop', 'drop', or None (keep)."""
    if arg == "--":
        return "stop"

    # PCH flags (value is attached, e.g. /Yu"foo.pch")
    if arg.startswith(("/Yu", "/Yc", "/Fp", "/FI")):
        return "drop"

    # Output / compilation unit flags
    if arg.startswith(("/Fo", "/Fd")) or arg in _DROP_EXACT:
        return "drop"

    # Tooling / cosmetic flags that are irrelevant or harmful for header parsing
    if re.match(r"^[-/]fsanitize", arg):
        return "drop"
    if arg.startswith("-Werror") or arg == "/WX":
        return "drop"
    if arg.startswith("-fcolor") or arg.startswith("-fdiagnostics-absolute"):
        return "drop"

    return None


def filter_compile_args(args: list[str]) -> list[str]:
    """Keep flags that are meaningful when parsing a header in isolation."""
    filtered: list[str] = []
    for arg in args:
        action = _should_drop_arg(arg)
        if action == "stop":
            break
        if action == "drop":
            continue
        filtered.append(arg)
    filtered.extend(_HEADER_PARSE_FLAGS)
    return filtered


def _entry_args(entry: dict) -> list[str] | None:
    arguments = entry.get("arguments")
    if isinstance(arguments, list) and arguments:
        return [str(a) for a in arguments]
    command = entry.get("command")
    if isinstance(command, str) and command:
        return split_command(command)
    return None


def _read_headers(headers_file: Path) -> list[str]:
    text = headers_file.read_text(encoding="utf-8")
    return [line.strip() for line in text.splitlines() if line.strip()]


def _write_text_if_changed(path: Path, content: str) -> bool:
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.is_file() and path.read_text(encoding="utf-8") == content:
        return False
    path.write_text(content, encoding="utf-8", newline="\n")
    return True


def _is_stale(output: Path, *inputs: Path) -> bool:
    if not output.is_file():
        return True
    out_m = output.stat().st_mtime
    for inp in inputs:
        if not inp.is_file() or inp.stat().st_mtime > out_m:
            return True
    return False


def compile_db(
    compile_commands: Path,
    headers_file: Path,
    output: Path,
    flags_from: str,
    *,
    quiet: bool = False,
) -> int:
    if not compile_commands.is_file():
        buildlog.error(f"compile_commands.json not found: {compile_commands}")
        return 1
    if not headers_file.is_file():
        buildlog.error(f"Headers file not found: {headers_file}")
        return 1

    try:
        flags_re = re.compile(flags_from)
    except re.error as exc:
        buildlog.error(f"Invalid FLAGS_FROM regex '{flags_from}': {exc}")
        return 1

    with compile_commands.open(encoding="utf-8-sig") as fh:
        db = json.load(fh)

    if not isinstance(db, list) or not db:
        buildlog.error("compile_commands.json is empty")
        return 1

    # First entry whose path matches FLAGS_FROM. TUs of the same logical
    # target share essentially the same flags after the source file argument.
    stolen: dict | None = None
    for entry in db:
        if not isinstance(entry, dict):
            continue
        file_path = entry.get("file")
        if not isinstance(file_path, str):
            continue
        if flags_re.search(file_path.replace("\\", "/")):
            stolen = entry
            break

    if stolen is None:
        buildlog.error(
            f"No entries matching '{flags_from}' found in compile_commands.json"
        )
        return 1

    raw_args = _entry_args(stolen)
    if not raw_args:
        buildlog.error(
            f"Matched compile_commands entry has no command/arguments: {stolen.get('file')}"
        )
        return 1

    directory = stolen.get("directory", "")
    if not isinstance(directory, str) or not directory:
        buildlog.error("Matched compile_commands entry has no directory")
        return 1

    filtered_args = filter_compile_args(raw_args)
    headers = _read_headers(headers_file)

    # Each header is a separate TU that uses the stolen (and cleaned) flags.
    # `arguments` avoids the quoting pitfalls of a single `command` string.
    entries = [
        {
            "directory": directory,
            "file": hdr,
            "arguments": filtered_args + [hdr],
        }
        for hdr in headers
    ]

    content = json.dumps(entries, indent=2) + "\n"
    wrote = _write_text_if_changed(output, content)
    if not quiet:
        state = "Generated" if wrote else "Up-to-date"
        buildlog.info(
            f"{state} reflection compilation database: {len(headers)} headers"
        )
    return 0


def write_impl(
    headers_file: Path,
    source_dir: str,
    gen_dir: str,
    output: Path,
) -> int:
    if not headers_file.is_file():
        buildlog.error(f"Headers file not found: {headers_file}")
        return 1

    lines = ["// <auto-generated>", "// DO NOT EDIT!", ""]
    for header in _read_headers(headers_file):
        rel = generated_header_rel(header, source_dir).replace("\\", "/")
        lines.append(f'#include "{rel}"')

    _write_text_if_changed(output, "\n".join(lines) + "\n\n")
    return 0


def _run_cppreflector(
    cppreflector: Path,
    header: str,
    gen_header: Path,
    db_dir: Path,
    gen_dir: Path,
) -> tuple[str, int, str]:
    gen_header.parent.mkdir(parents=True, exist_ok=True)
    cmd = [
        str(cppreflector),
        f"--single-header={header}",
        f"--output={gen_header}",
        f"-p={db_dir}",
        f"--output-dir={gen_dir}",
    ]
    proc = subprocess.run(cmd, capture_output=True, text=True)
    log = (proc.stdout or "") + (proc.stderr or "")
    return header, proc.returncode, log


def generate(
    headers_file: Path,
    source_dir: str,
    gen_dir: Path,
    compile_commands: Path,
    flags_from: str,
    cppreflector: Path,
    jobs: int,
) -> int:
    gen_dir = Path(gen_dir)
    db_dir = gen_dir / "reflection_db"
    db_json = db_dir / "compile_commands.json"
    impl_file = gen_dir / "reflection_impl.cpp"

    if not cppreflector.is_file():
        buildlog.error(f"cppreflector tool not found: {cppreflector}")
        return 1

    rc = compile_db(compile_commands, headers_file, db_json, flags_from, quiet=True)
    if rc != 0:
        return rc

    headers = _read_headers(headers_file)
    stale: list[tuple[str, Path]] = []
    skipped = 0
    for header in headers:
        gen_h = gen_dir / generated_header_rel(header, source_dir)
        if _is_stale(gen_h, Path(header), db_json):
            stale.append((header, gen_h))
        else:
            skipped += 1

    workers = jobs if jobs > 0 else (os.cpu_count() or 1)
    generated = 0
    failed: list[tuple[str, str]] = []

    def run(item: tuple[str, Path]) -> tuple[str, int, str]:
        header, gen_h = item
        return _run_cppreflector(cppreflector, header, gen_h, db_dir, gen_dir)

    if stale:
        if workers == 1 or len(stale) == 1:
            results = [run(item) for item in stale]
        else:
            results = []
            with ThreadPoolExecutor(max_workers=min(workers, len(stale))) as pool:
                futs = [pool.submit(run, item) for item in stale]
                for fut in as_completed(futs):
                    results.append(fut.result())
        for header, code, log in results:
            if code != 0:
                failed.append((header, log))
            else:
                generated += 1
                buildlog.raw(log)

    if failed:
        for header, log in failed:
            buildlog.error(f"failed for {header}")
            buildlog.raw(log)
        return 1

    rc = write_impl(headers_file, source_dir, str(gen_dir), impl_file)
    if rc != 0:
        return rc

    buildlog.info(
        f"{generated} files (re)generated, {skipped} up-to-date, " f"{len(headers)} total"
    )
    return 0


def _build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Reflection codegen driver for cppreflector.",
    )
    sub = parser.add_subparsers(dest="action", required=True)

    gen = sub.add_parser(
        "generate",
        help="Filter the compilation DB, run cppreflector, write reflection_impl.cpp.",
    )
    gen.add_argument("--headers-file", type=Path, required=True)
    gen.add_argument("--source-dir", required=True)
    gen.add_argument("--gen-dir", type=Path, required=True)
    gen.add_argument("--compile-commands", type=Path, required=True)
    gen.add_argument("--flags-from", default=_DEFAULT_FLAGS_FROM)
    gen.add_argument("--cppreflector", type=Path, required=True)
    gen.add_argument(
        "--jobs",
        type=int,
        default=0,
        help="Parallel cppreflector invocations (0 = cpu count).",
    )

    db = sub.add_parser(
        "compile-db",
        help="Write a filtered compile_commands.json for cppreflector.",
    )
    db.add_argument("--compile-commands", type=Path, required=True)
    db.add_argument("--headers-file", type=Path, required=True)
    db.add_argument("--output", type=Path, required=True)
    db.add_argument("--flags-from", default=_DEFAULT_FLAGS_FROM)

    impl = sub.add_parser(
        "write-impl",
        help="Write the aggregate reflection_impl.cpp that #includes every .gen.h.",
    )
    impl.add_argument("--headers-file", type=Path, required=True)
    impl.add_argument("--source-dir", required=True)
    impl.add_argument("--gen-dir", required=True)
    impl.add_argument("--output", type=Path, required=True)

    return parser


def main(argv: list[str] | None = None) -> int:
    args = _build_parser().parse_args(argv)
    if args.action == "generate":
        return generate(
            headers_file=args.headers_file,
            source_dir=args.source_dir,
            gen_dir=args.gen_dir,
            compile_commands=args.compile_commands,
            flags_from=args.flags_from,
            cppreflector=args.cppreflector,
            jobs=args.jobs,
        )
    if args.action == "compile-db":
        return compile_db(
            compile_commands=args.compile_commands,
            headers_file=args.headers_file,
            output=args.output,
            flags_from=args.flags_from,
        )
    if args.action == "write-impl":
        return write_impl(
            headers_file=args.headers_file,
            source_dir=args.source_dir,
            gen_dir=args.gen_dir,
            output=args.output,
        )
    buildlog.error(f"Unknown action: {args.action}")
    return 2


if __name__ == "__main__":
    buildlog.setup("cpp-reflector")
    sys.exit(main())
