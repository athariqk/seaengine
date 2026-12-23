# Resource toolchain wiring — research notes and implementation record

Date: 2026-12-22

This file records the implemented resource-toolchain rewrite: the tools library, compiler/server
targets, descriptor sidecars, compiler IPC, and the editor's hot-reload client. It replaces the
earlier plans (`.compile` sidecars, `ncore-resc`/`ncore-resd`, `save_physical`, pack-only builds)
that were superseded during the rewrite.

## Architecture

```
ncore-tools (shared library, ncore/tools/common/)
  resources/compile_descriptor.*     required <source>.descriptor sidecar parser
  resources/compiler_context.*       dependency tree, hashing, output derivation
  resources/compiler.*               IResourceCompiler up-to-date check / compile / save
  resources/compiler_registry.*      resource-name -> compiler lookup
  resources/compile_database.*       SQLite cache + reverse dependency edges
  resources/compilers/               Image, EnvironmentMap, Shader, MaterialShader, Font
  resources/worker_protocol.*        NCA1 frames between server and compiler worker
  resources/server_protocol.h        header-only NCD1 frames between editor and server
  hashing/hash.*                     Fnv1a64 RAII/OOP hasher
  filesystem/path.*, watcher.*       platform path helpers + filesystem watcher

ncore-resourcec (ncore/tools/resource_compiler/)
  Single-file compile CLI and persistent `--worker` process.

ncore-resourced (ncore/tools/resource_server/)
  Headless watcher daemon driving ncore-resourcec workers; `--ipc` serves the
  editor protocol on stdio and leaves logs on stderr.

SeaEngine (seaengine/src/editor/io/asset_pipeline.*)
  Editor-owned IPC client. Spawns `ncore-resourced --ipc` as a child process.
  Does not link ncore-tools; it shares only the header-only server_protocol.h.
```

`ncore-tools` includes `ncore`; `ncore` never includes or links `ncore-tools` or `seaengine`.
`ncore-tools` is deliberately not linked into `SeaEngine` because it pulls in the compiler stack
(Slang, stb, FreeType, SQLite). `bundler.h/.cpp` remain in the tree but are untouched and excluded
from the library build; pack generation is deferred and the runtime is loose-only for now.

## Compiled artifact (NCRS)

`ResourceFormatSaverBinary::serialize_resource()` builds the bytes; `IResourceCompiler::save_resource()`
writes them to the physical output path through `std::ofstream`. `ResourceFormatSaverBinary` has no
physical-save method.

Layout (little-endian, native POD writes):

```
"NC​RS" (4 bytes)
u32 container_version = ResourceHeader::CURRENT_VERSION (1)
u32 resource type/format id (ResourceTypeId::value)
u32 resource_version
u64 source_hash (combined dependency-chain hash)
u32 install_dependency_count
  repeat: u16 path_length + UTF-8 path bytes (data/... fs::Path)
payload ... to end of stream
```

There is no v1/v0 fallback: formats are replaced outright and outputs are rebuilt. The runtime loader
checks the container version and the resource class version.

### Output naming

`ResourceCompileContext::get_output_path()` builds the logical path
`data/<source-root-relative source path>.<format-id>`; `fs::Path` lowercases it. The physical output
is `<output_root>/<source-root-relative source path>.<format-id>` and the DB stores the
output-root-relative entry.

The source filename (including its source extension) is preserved and the compiled extension is
appended:

- `shaders/compute/fft_compute.slang` -> `shaders/compute/fft_compute.slang.nshd`
- `shaders/materials/water.slang` -> `shaders/materials/water.slang.nmts`
- `images/water.png` -> `images/water.png.nimg`
- `images/kloppenheim_01_puresky_4k.hdr` -> `images/kloppenheim_01_puresky_4k.hdr.ncem`
- `fonts/SpaceGrotesk-SemiBold.ttf` -> `fonts/SpaceGrotesk-SemiBold.ttf.nfnt`

`ResourceLoader::resolve_path()` accepts the raw source path used at call sites
(`data/shaders/materials/water.slang`) and resolves it to the artifact by appending the requested
format id (`data/shaders/materials/water.slang.nmts`). An explicit compiled path is also accepted.

## Descriptor sidecars (`<source>.descriptor`)

Every compilable source requires a sibling `<source>.descriptor` file. The sidecar is an SJSON/reflected
subset object parsed with `parse_var()` into `ResourceCompileDescriptor`. There is no fallback or
type inference: a missing sidecar, missing/invalid `type`, or unregistered type is an error (and a
missing type trips `NC_ASSERT_MSG` in the context builder).

```sjson
type = "MaterialShader"       // required; matches IResourceCompiler::get_resource_name()
version = 1                   // optional positive u32
compile_dependencies = [ ... ] // optional string[] authored inputs
install_dependencies = [ "data/..." ] // optional data/ fs::Path[]
options = { ... }             // optional object merged into compiler options
// Extra top-level members are also merged into options for compiler-specific import settings
```

The reserved keys are `type`, `version`, `compile_dependencies`, `install_dependencies`, `options`.
Relative `compile_dependencies` resolve against the source root. Compilers read `get_data()` for
import options (e.g. `flip_y`, `color_space`) and copy `install_dependencies` into the artifact
header.

All 17 compilable assets in `seaengine/data` have `.descriptor` sidecars. `water_common.slang` and
`environment_common.slang` are include-only and intentionally have none; they are never compile roots.

## Compile pipeline

`ResourceCompileContext` owns path normalization, descriptor loading, the recursive dependency tree,
and output derivation. `IResourceCompiler::perform_up_to_date_check()` prepares the context,
validates the descriptor type against the compiler, computes the combined hash, and decides whether
compilation is needed. `IResourceCompiler::compile()` runs `compile_impl()`, then writes success
(record + dependency edges) or failure (`store_failure`, preserving edges when possible) to the DB.

Combined hash (`ResourceCompileInfo::calculate_combined_hash()`):

- hashable descriptor node: node-kind marker `1`, `compiler_version`, descriptor `version` if present,
  raw bytes of `<source>.descriptor`, then the source file hash and each dependency hash;
- raw dependency node (no sidecar): marker `0` and the dependency's own content hash.

Dependency construction (`compiler_context.cpp`): descriptor `compile_dependencies` plus
compiler-reported `get_additional_dependencies()` (Slang `#include` scanning). Dependencies are
normalized, deduplicated, and checked for circular chains. For a nested dependency without a
`.descriptor` sidecar (e.g. `water_common.slang`) the file is hashed directly as a raw dependency
and contributes an errorless node with marker `0`; it produces no artifact. Changing
`water_common.slang` therefore invalidates exactly the shader roots that include it.

Up-to-date check skips compilation only when force is off, the DB is open, the stored record hash
and output entry match, and the physical output file exists. Compilation writes output via
`IResourceCompiler::save_resource()` (`ResourceFormatSaverBinary::serialize_resource()` +
`std::ofstream`), creating parent directories.

The DB is SQLite (`ncore/tools/common/external/sqlite3`) with tables
`compiled_resource(resource, output, source_hash)`, `compile_dependency(resource, path)`, and
`meta(key, value)`. Resource/dependency keys are lowercased source-root-relative paths; output is
output-root-relative. `store()` evicts any other record claiming the same output entry.

## Tools

### `ncore-resourcec`

Flags: `--compile <source>`, `--root <source_root>`, `--outdir <output_root>`, optional
`--source-root`/`--output-root` overrides, `--db <path>`, `--worker`, `--compiler-fingerprint <s>`,
`--force`, `--quiet`.

- Single compile requires `--compile`, `--root`/`--outdir` (or explicit source/output roots). With
  `--db`, a fresh cache skips up-to-date sources (`SKIP`, exit 0) and compiles otherwise (`OK`, exit
  0); failures print diagnostics and exit non-zero.
- Opening the DB validates `schema_version` (`SCHEMA_VERSION = "1"`) and `compiler_fingerprint`;
  changes clear compiled records while keeping dependency edges. If `--compiler-fingerprint` is not
  passed, the tool derives one from its executable size + mtime on Windows.
- `--worker` requires `--db` and speaks the NCA1 protocol on binary stdio: `HELLO`, `COMPILE`
  (`task_id`, `force`, `source`, `source_root`, `output_root`), `RESULT` (`task_id`, `result`,
  `skipped`, `diagnostics`), `QUIT`. Workers have a detached stdin reader thread and stay alive
  between requests. Logs stay on stderr.

### `ncore-resourced`

Flags: `--root <source_root>` (default `../../../../seaengine/data`), `--outdir <output_root>`
(default `data`), `--compiler <path>` (default `ncore-resourcec.exe`), `--db <path>` (default
`<outdir>/asset_cache.db`), `--workers 1..16` (default 2), `--debounce <seconds>` (default 0.15),
`--force`, `--compile-all`, `--ipc`, `--quiet`.

The daemon scans sources with a recognized extension **and** a `.descriptor` sidecar, ignores the
output root, watchers source files and sidecars, debounces/dedupes changes, and drives persistent
`ncore-resourcec --worker --db <cache> --compiler-fingerprint <fp>` processes. Worker stderr is kept
as compile diagnostics. Crashed workers are restarted (up to 5 times), their in-flight record is
erased, and the request is reported failed. On shutdown a busy worker's record is erased so partial
outputs are never trusted.

Incremental behavior:

- A changed source with a sidecar queues itself; a changed sidecar maps back to its source. A changed
  file also queues every cached reverse dependency (`dependents_of`). Deleting/renaming a source
  deletes its output and record and re-queues dependents.
- If the cache has no records for a top-level directory yet, the first change does a cold fan-out scan
  of that directory to build the dependency graph; subsequent edits use the narrow reverse-edge path.
- `request_compile_all(force)` queues every sidecar-backed source. `--compile-all` does this at
  startup.
- Events emitted for IPC callers: `COMPILE_STARTED`, `COMPILE_FINISHED` (`key`, output-root-relative
  `output`, `success`, `skipped`, `diagnostics`), and `SOURCES_CHANGED`.

### Server IPC (`--ipc`)

Header-only `ncore_tools/resources/server_protocol.h` defines the NCD1 frame protocol:
`magic "NCD1" | u32 payload_size | payload`; payload starts with `u8 type` then little-endian
fields (strings are u32 byte length + UTF-8). Messages:

- Server -> client: `HELLO` (u32 version), `SOURCES` (list of lowercased source-root-relative keys),
  `COMPILE_STARTED` (key), `COMPILE_FINISHED` (key, success, skipped, output, diagnostics), `FATAL`
  (message).
- Client -> server: `COMPILE` (key, force), `COMPILE_ALL` (force), `QUIT`.

With `--ipc`, `ncore-resourced` switches stdio to binary, writes `HELLO` and an initial `SOURCES`
in `on_init()`, and starts a stdin reader thread. `ResourceServer::init()` also queues
`SOURCES_CHANGED`, so clients must tolerate duplicate `SOURCES` frames. `update(0.0)` is called in
IPC mode because the server uses its own steady clock. Daemon logs remain on stderr. `ServerFrameReader`
is incremental and resyncs on the magic; payload cap is 16 MiB.

## Editor asset pipeline

`AssetPipeline` (`seaengine/src/editor/io/asset_pipeline.*`) is owned by `Editor`.

Configuration (`Assets` block in `settings.cfg`, read via `Scene::get_app_ctx()->config`):

- `enabled` (bool, default false) — spawn `ncore-resourced --ipc` on startup;
- `source_root` (default `../../../../seaengine/data`);
- `output_root` (default `data`; must match the directory `ResourceLoader` mounts as `data/`);
- `compiler_path` (default `ncore-resourcec.exe`);
- `db_path` (optional; server defaults to `<output_root>/asset_cache.db`);
- `workers` (1..16, default 2), `debounce_seconds` (default 0.15).

Tool paths resolve against CWD first, then the executable directory; a relative source root resolves
against CWD then the executable directory.

Runtime flow (`update()` each editor frame):

1. Drain child stdout into `ServerFrameReader` and handle frames; drain child stderr into a 4 KiB
   tail (logs never block the pipe).
2. After `HELLO` and the first `SOURCES` frame arrive, send `COMPILE_ALL { force = false }` once and
   mark all source keys pending.
3. `COMPILE_STARTED` moves a key from pending to in-flight; `COMPILE_FINISHED` clears both and
   records the output entry. A successful **non-skipped** compile attempts a hot reload:
   `ResourceLoader::find(fs::Path("data/" + output))`; if cached, `load(path, LoadMode::REFRESH)`
   refreshes the live object in place and counts a reload. Skipped (up-to-date) results do not
   reload.
4. Failures set `last_ok = false` and put diagnostics in the status. A `FATAL` frame sets the fatal
   flag. If the child exits unexpectedly, the pipeline disables itself and reports exit code plus
   the last non-empty stderr line.
5. `set_enabled(false)`/`stop()` sends `QUIT`, waits briefly while draining pipes, then terminates
   the child if needed. `compile(key)` and `reload_all()` request forced rebuilds.

The Assets panel (`seaengine/src/editor/panels/assets_panel.cpp`) lists plain source keys grouped by
top-level directory, shows the configured source/output roots, status, pending/in-flight state,
compiled count/reloaded count, per-key compile buttons, a recompile-all button, and a watch toggle.

## Verification performed

- Debug build succeeds for `ncore`, `ncore-tools`, `ncore-resourcec`, `ncore-resourced`, and
  `SeaEngine` (`SeaEngine_d.exe`).
- IPC smoke test cold `COMPILE_ALL`: 17/17 sources finished successfully, 0 failures;
  `shaders/compute/water_common.slang` is not in the source list and is not compiled.
- Warm session: 17/17 succeeded and 17/17 were `skipped` (up to date).
- Incremental test: editing `water_common.slang` rebuilt exactly 5 dependents
  (`fft_compute`, `fft_unpack`, `spectrum_compute`, `spectrum_modulate`, `transpose`); restoring
  it rebuilt the same 5 and exited 0.
- Include-only dependencies work through raw-file hashing; `water_common.slang.descriptor` was
  intentionally removed.

## Known limits / follow-ups

- Runtime is loose-only. Packs/manifests/bundler are deferred; `bundler.h/.cpp` are excluded from the
  library build and not touched.
- Only resources already cached in `ResourceLoader` are hot-reloaded. Derived resources (e.g. a
  resource data are not recursively rebuilt; shaders are the fully supported case.
- The editor links no tools library; future editor descriptor authoring/inspection must either stay
  on the IPC protocol or add a narrow API.
- Asset compilation is not a CMake build target. Run `ncore-resourced`/`ncore-resourcec` manually or
  enable `Assets.enabled` in the editor's `settings.cfg` to produce loose `data/` artifacts.
