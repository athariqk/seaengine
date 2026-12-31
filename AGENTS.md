# AGENTS.md

Guidance for AI coding agents working in this repository.

SeaEngine is a pre-alpha ocean exploration sandbox. The engine (`ncore`) is a reusable C++23
library; the app (`seaengine`, CMake target `SeaEngine`) is one executable that runs either the
immersive **Explore Mode** or the in-binary **editor**.

Companion docs — read them instead of guessing:

| Doc | Contents |
|---|---|
| `docs/architecture.md` | Module map, dependency rules, frame flow, resource pipeline, water pipeline, where to add things |
| `GLOSSARY.md` | Canonical vocabulary (clipmap, cascade, prepare, descriptor, world cell, …) |
| `docs/adr/` | Architecture decisions (see `0001-world-precision.md`, `0002-asset-descriptors.md`, `0003-resource-system.md`) |
| `docs/agents/issue-tracker.md` | Spec/issue conventions under `.scratch/` |
| `docs/agents/domain.md` | How skills consume `GLOSSARY.md` + ADRs |
| `docs/seaengine-vision.md` | Product vision and priorities |
| `.scratch/resource-toolchain-wiring.md` | Implemented resource toolchain/editor hot-reload notes |

## Repository at a glance

```
ncore/        Engine library (nc::), shared ncore.dll / ncore_d.dll; vendored deps in ncore/external/
ncore/tools/  Toolchain (nc::tools): ncore-tools library, ncore-resourcec, ncore-resourced
toolchain:
  ncore/tools/common/            Shared SQLite cache, descriptor/context/compilers, hashing, watcher, IPC protocols
  ncore/tools/resource_compiler/ ncore-resourcec (single-file CLI + persistent worker)
  ncore/tools/resource_server/   ncore-resourced (watcher daemon + `--ipc` editor server)
seaengine/    App (sea::), target `SeaEngine`; editor in seaengine/src/editor/, water in src/water/
tools/        tools/reflector — ncore-reflector (RTTI codegen)
scripts/      Build helpers (functions.cmake, generate_reflection.py, resbuild.py, buildlog.py, tidy.ps1, format.ps1)
legacy/       Archived prototypes (eons-game, premake). NOT built — do not add features here.
docs/         Vision, architecture, ADRs, agent docs
.scratch/     Specs and issue tickets (archived specs under .scratch/archive/)
```

## First reads

If `graphify-out/graph.json` exists, run `graphify query` for the question before opening this list.

1. `ncore/include/ncore.hpp` — umbrella header, shows every public include
2. `ncore/include/ncore/application.h` — `Application`, `AppDesc`, lifecycle
3. `ncore/include/ncore/app_context.h` — `AppContext`: services, config, app desc
4. `ncore/include/ncore/filesystem/filesystem.h` + `path.h` — loose `data/`/`user/` mounts
5. `ncore/include/ncore/runtime/scene.h` — `Scene`: default `IGameWorld`, plugin registration
6. `ncore/include/ncore/runtime/node.h` — `Node`: thin wrapper over an ECS entity
7. `ncore/include/ncore/runtime/ecs/ecs_world.h` — `EcsWorld` (Flecs wrapper)
8. `ncore/include/ncore/runtime/ecs/ecs_system.h` — `EcsSystemBuilder`, phases, ordering
9. `ncore/include/ncore/runtime/ecs/ecs_query.h` — `EcsTableIterator`, `EcsIterState`, `EcsQueryBuilder`
10. `ncore/include/ncore/runtime/components.h` — engine components (`Transform3DComponent`, …)
11. `ncore/include/ncore/types/types.h` — RTTI (`NSTRUCT_V`, `NCLASS`, `NC_COMPONENT`, `NC_PROPERTY`)
12. `ncore/include/ncore/runtime/resources/*.h` — resource model (`IResource::prepare`)
13. `ncore/include/ncore/services/{resource_loader,resource_saver,render_device}.h` +
    `ncore/include/ncore/io/{resource_format_binary,resource_header}.h`
    - `NCRS` container, load modes, records/events, services; `RenderDevice` owns the GPU backend
14. `ncore/include/ncore/services/service.h`, `servicedb.h`; `seaengine/src/renderer/compositor.h`
    - `Compositor` (seaengine) sits above ncore `RenderDevice`
15. `seaengine/src/main.cpp` - entry point, `--editor` flag, Debug override, `user/settings.cfg`
16. `seaengine/src/main_scene.cpp` - how the app scene is assembled (camera, skybox, water, editor)
17. `seaengine/src/water/` — `water_sim`, `water_mesh` (clipmap), `wave_generator` (JONSWAP + FFT)
18. `seaengine/src/editor/editor_bootstrap.h` + `editor.h` — editor entry points
19. `ncore/tools/common/include/ncore_tools/resources/{compiler_context,compiler,compile_descriptor,compile_database}.h`
20. `ncore/tools/resource_compiler/main.cpp`, `ncore/tools/resource_server/src/main.cpp`,
    `ncore/tools/common/include/ncore_tools/resources/server_protocol.h`
21. `seaengine/src/editor/io/resource_pipeline.*` — editor IPC client and in-place hot reload
22. `seaengine/src/editor/panels/assets_panel.*` — Assets panel
23. `seaengine/CMakeLists.txt`, `ncore/CMakeLists.txt`, `ncore/src/CMakeLists.txt`,
    `ncore/include/CMakeLists.txt`, `ncore/tools/CMakeLists.txt` — targets/source lists

## Build and run (Windows)

Presets use **Ninja Multi-Config**: one configure per platform, with Debug and Release sharing a
build tree. `Dist` keeps its own tree because `NCORE_STATIC_DEPS` is a configure-time switch.

```powershell
# Configure (only when the preset/cache is stale)
cmake --preset windows

# Build Debug (all default targets: SeaEngine, ncore, ncore-tools, tools)
cmake --build --preset windows-debug
# equivalent: ninja -C build/windows SeaEngine

# Build Release
cmake --build --preset windows-release
# equivalent: ninja -C build/windows -f build-Release.ninja SeaEngine

# Fast loops while editing engine/tools
cmake --build --preset windows-debug --target ncore
cmake --build --preset windows-debug --target ncore-resourcec ncore-resourced

# Dist (static deps, separate tree)
cmake --preset windows-dist
cmake --build --preset windows-dist
```

Output: `build/windows/bin/Debug/` and `build/windows/bin/Release/`. Debug builds apply
`DEBUG_POSTFIX "_d"` to `SeaEngine` and `ncore` only:

```
SeaEngine_d.exe   ncore_d.dll   ncore-reflector.exe
ncore-resourcec.exe   ncore-resourced.exe   ncore-tools.dll
```

Run (working directory is the output bin dir, which holds `./data`):

```powershell
.\build\windows\bin\Debug\SeaEngine_d.exe            # editor in Debug (see below)
.\build\windows\bin\Debug\SeaEngine_d.exe --editor   # explicit
.\build\windows\bin\Release\SeaEngine.exe            # Explore Mode
```

### Modes

- **Explore Mode** — immersive free-cam sandbox, no authoring UI. Selected by **not** passing
  `--editor`.
- **Editor mode** — `--editor`. Boots `sea::editor::bootstrap_editor()`; panels, dockspace,
  scene tree, inspector, assets, console.
- **Debug builds force editor mode on** (`seaengine/src/main.cpp`, `#if defined(DEBUG)` sets the
  flag). This is intended for now: Explore Mode requires a Release/Dist build. There is no in-app
  mode toggle yet.

### Build targets

| Target | What it is |
|---|---|
| `SeaEngine` | The app executable (`SeaEngine_d.exe` Debug; includes editor sources) |
| `ncore` | Engine shared library (`ncore_d.dll` Debug) |
| `ncore-tools` | Shared toolchain library (`ncore-tools.dll`), links `ncore` |
| `ncore-reflector` | Build-time RTTI code generator (`tools/reflector`) |
| `ncore-resourcec` | Resource compiler CLI + persistent `--worker` process |
| `ncore-resourced` | Watcher daemon + `--ipc` editor server; depends on `ncore-resourcec` |

Asset compilation is **not** a CMake build step (there is no `asset_pipeline` target and no
`ncore-assetc`/`ncore-assetd`). Run `ncore-resourced` / `ncore-resourcec` manually or enable the
editor pipeline via `Assets.enabled` in the user config to write loose artifacts under `data/`.

`legacy/eons-game` is **not** part of the build (`#add_subdirectory(eons-game)`); there is no
`EonsPrototype` target any more.

### Notes / workarounds

- Do **not** delete or reconfigure `build/` unnecessarily; the existing build tree is canonical and
  a full reconfigure is slow. Never edit files under `build/`.
- Presets are Ninja Multi-Config: pick the config with a build preset (`cmake --build --preset
  windows-release`) or `--config`/`-f build-Release.ninja`. Plain `ninja -C build/windows <target>`
  builds the default config (Debug).
- Linking may fail with `machine type x86 conflicts with x64` if the shell's `LIB` env var points at
  x86 MSVC libs. Point `LIB` at the x64 toolchain libs:
  `$env:LIB = "...\VC\Tools\MSVC\<ver>\lib\x64;...\Windows Kits\10\lib\<ver>\ucrt\x64;...\um\x64"`.

### AddressSanitizer (opt-in)

ASAN is **off by default** (`SEAENGINE_ENABLE_ASAN` option in the root `CMakeLists.txt`). ASAN is a
configure-time switch (it changes the CRT to `/MD` and instruments the vendored libs), so it gets its
own build tree:

```powershell
cmake --preset windows-asan
cmake --build --preset windows-asan-debug
```

- Requires `find_package(LLVM)`; Debug then uses the release CRT (`/MD`) because clang-cl rejects
  `/MDd` with `/fsanitize=address`.
- `clang_rt.asan_dynamic-x86_64.dll` is copied next to the executable when available.
- Under ASAN (`NCORE_ASAN`), mimalloc is bypassed: `new`/`delete` use the ASAN-tracked CRT and
  `memalloc*` route to `malloc`/`free` (`ncore/src/memory.cpp`).
- Windows has no LeakSanitizer, so `ncore/src/asan_leaks.cpp` installs malloc/free hooks
  and prints a leak report at exit, grouped by allocation stack and symbolized via dbghelp. The live
  set is sharded (32 shards) so allocations on one thread (render, asset import) do not serialize
  on a process-wide lock.
- ASAN is tuned for interactive use: `ncore/include/ncore/asan_defaults.h` exports
  `__asan_default_options` from each **executable** (the sanitizer only looks the symbol up in the
  main module) with `malloc_context_size=2:quarantine_size_mb=32:thread_local_quarantine_size_kb=512`.
  With the stock `malloc_context_size=30` a `water.slang` compile costs ~7–9 s CPU here; the tuned
  defaults bring it to ~1.5–2 s, which is what keeps editor shader hot reload usable.
- Environment wins over those defaults, so a dedicated hunt can still ask for full stacks:
  `ASAN_OPTIONS=malloc_context_size=20:fast_unwind_on_malloc=0` plus
  `ASAN_SYMBOLIZER_PATH=<llvm>/llvm-symbolizer.exe` (set automatically in the VS debugger
  environment for the `SeaEngine` target).

## Logs and crash diagnosis

- Runtime config is `user/settings.cfg` (virtual path via `FileSystem`): the user dir is
  `AppDesc.user_dir` if set, otherwise `SDL_GetPrefPath`. `seaengine/misc/settings.cfg` is the
  reference template and is **not** copied automatically; a missing config warns and falls back to
  defaults.
- App log path comes from the `Log` block (`file_path`, default `user/logs/seaengine.log`) and is
  resolved through the mounted `user/` dir. `level` is numeric: 0 trace … 5 critical;
  `overrides = channel:level`. Debug builds add a `Debug` log level.
- Check `ERROR`/`FATAL`/`sentinel`/`assert` first, and inspect the startup log lines for `Config
  file ... loaded` and `Log file path=...` to locate the active user dir/log.

```powershell
Get-ChildItem $env:APPDATA -Recurse -Filter seaengine.log -ErrorAction SilentlyContinue
Select-String -Path (Get-ChildItem $env:APPDATA -Recurse -Filter seaengine.log).FullName -Pattern "ERROR|FATAL|sentinel|assert"
```

## Architecture in brief

Dependency direction (enforced by review; see `docs/architecture.md` for the full map):

```
seaengine (app + editor)  →  ncore/runtime  →  ncore/services  →  ncore/{io,graphics,os,audio,events,structs,types,utils}
                                        ↗  backends (diligent, flecs, nflibs, physfs, sdl)
ncore/tools (ncore-tools)  →  ncore
```

- Top-level ncore headers (`collection.h`, `string.h`, `errors.h`, `memory.h`, `random.h`,
  `typedefs.h`, `version.h`, `alloc_overrides.h`) are the foundation layer; there is no
  `foundation/` subdirectory.
- `seaengine/src/renderer/` owns `Compositor` (`spatial_renderer`, `canvas_renderer`); ncore
  resources and `RenderDevice` stay in ncore and never include `seaengine`.
- `ncore/services/**` must **not** include `ncore/runtime/**` (no exception).
- `ncore` must never include or link `seaengine` or `ncore-tools`.
- `SeaEngine` links only `ncore`; it does not link `ncore-tools`. The editor includes only the
  header-only `ncore_tools/resources/server_protocol.h` from `ncore/tools/common/include`.
- `Compositor` (seaengine) borrows `RenderDevice` (ncore) from `AppContext::services`; ncore must
  not reference `Compositor` or `RenderState`. Only `seaengine` registers `register_video_plugin`.
- Vendored trees (`ncore/external/**`, `seaengine/external/**`, `ncore/tools/common/external/**`)
  are read-only.
- Offline resource compilers live under `ncore/tools/`, not `ncore/services/`.

Startup / frame:

- `Application::init()` registers types/factory, initializes `FileSystem` (mounts `./data` at
  `data/` and the user dir at `user/`), loads `user/settings.cfg`, and lets `GameApplication`
  provide services: `OperatingSystemService`, `EventBus`, `RenderDevice`, `InputService`, `AudioService`,
  `ResourceLoader`, `ResourceSaver`. Services are initialized with the config.
- `GameApplication::on_init()` calls `create_world()` (`MainScene`) and `scene.on_ready()`.
  `Scene::on_ready()` registers ncore `register_core_plugin` / `register_inputs_plugin` /
  `register_audio_plugin` / `register_debug_plugin`, bootstraps default systems, ensures the root
  node, and finalizes ordering. `MainScene::on_ready()` then registers seaengine's
  `register_video_plugin` (which adds `RenderState` and owns `Compositor`), finalizes ordering
  again, and builds content/editor.
- Per frame: fixed updates at 60 Hz and variable update → `Scene::on_variable_update(dt)` runs
  pending tasks, pending node deletions, and `ecs_world.progress(dt)`.
- Phases: `INIT`, `PRE_FRAME`, `PRE_UPDATE`, `FIXED_UPDATE`, `UPDATE`, `POST_UPDATE`, `POST_FRAME`.
- Editor mode is consumed in `MainScene::on_ready()` → `bootstrap_editor`; `on_exit()` →
  `shutdown_editor`.

Resource → renderer:

- `ResourceLoader` is an `IService`; `load(path, LoadMode, type)` (and typed `load<T>(path)`) uses
  loose files through `FileSystem`. `resolve_path()` appends the compiled format extension to the
  source path unless an exact artifact path already exists. There are no packs/manifests yet.
- Compiled artifacts use the `NCRS` container: `"NCRS"`, container version `1`, format id, resource
  version, source hash, install dependency list, payload to end-of-stream. No v1 read fallback.
- `IResource::install(AppContext&)` materializes the live representation (neutral descriptors such as
  `MeshUploadDesc`, `Texture2DDesc`, `TextureCubeDesc`, `MaterialCreateDesc`, `ShaderProgramDesc`
  passed to ncore `RenderDevice`). `ResourceLoader` is given the `AppContext*` and runs `install()`
  as the final load/reload stage (best effort). The renderer never sees resource types.
- Components hold `Ref<T>` resources; `Ref<T>` fields persist as path/RID tags, never pointer bytes.
- `get_revision()` bumps on rebuild; `install()` is idempotent and main-thread only. Consumers still
  call it for in-memory resources, device-reset recovery, and dependency/revision propagation.
- `LoadMode::CACHED` returns an existing handle and attempts an ensure-install; `REPLACE` loads a new
  slot and retires the old RID; `REFRESH` reloads in place with `refresh_from()` + `mark_reloaded()`,
  re-runs `install()`, and emits `ReloadEvent`. Install dependencies resolve before `READY`.
- `ResourceSaver` is an `IService` (not constructed per use); `save()` is non-static. The binary
  saver builds bytes via public `serialize_resource()`; offline compilers write physical files with
  `std::ofstream` via `IResourceCompiler::save_resource()`.

Texture colour space:

- `Image` is the CPU-only RGBA8 pixel container (no GPU upload). Uploaded `Texture2d` textures are
  **sRGB-encoded LDR RGBA8** (`RGBA8_UNORM_SRGB`). The camera target is also `RGBA8_UNORM_SRGB`, so
  decode-on-sample + encode-on-write is an identity round trip: the source bytes must already be sRGB.
- `ncore-resourcec` normalizes at import (`load_image_rgba8_srgb`,
  `ncore/tools/common/src/resources/compilers/stb_image_load.*`): 16-bit sources are decoded at
  full precision and linear-light PNGs (ICC/gAMA, e.g. Poly Haven's "Linear sRGB" profiles) are
  encoded to sRGB. Descriptor `color_space` / `flip_y` options can override the default. Anything
  constructing a `Texture2d` outside the compilers must encode to sRGB.
- `Texture2d` (`ntex`) derives from `Image` and additionally stores `mip_count`; its inherited
  `pixels` blob holds the packed chain (mip 0 first, each level `max(1, w >> m) x max(1, h >> m)`).
  `Texture2dCompiler` generates the full chain down to 1×1 at compile time via
  `generate_mip_chain_rgba8_srgb()` (RGB box-filtered in linear light, alpha averaged linearly);
  options `mipmaps = false` opts out to a single level. `Texture2DDesc.mip_count` + packed `data`
  upload one immutable texture with per-mip subresources.
- `EnvironmentMap` is the linear HDR exception: `EnvironmentMapCompiler` decodes the equirect
  source to linear float (`load_image_rgba_linear_f32`; `.hdr` through `stbi_loadf`, other images
  via the sRGB path decoded to linear), then bakes an RGBA16F radiance cube, a GGX-prefiltered
  RGBA16F specular mip chain, and 9 SH irradiance/pi coefficients. Shaders apply exposure and
  ACES tone mapping themselves (`environment_common.slang`) before writing to the sRGB target.

## Editor module

- Location: `seaengine/src/editor/` (always compiled into the `SeaEngine` target; no separate
  library or executable).
- Structure: `editor.*` (shell), `editor_factory`, `editor_selection`, `editor_components`,
  `editor_bootstrap`, plus `panels/`, `inspector/` (property grid + drawers + widgets + plugins),
  `io/` (`resource_pipeline`: editor-owned `ncore-resourced --ipc` client + hot reload),
  `plugins/gui_plugin` (ImGui service), `fs/`, `backends/imgui/`.
- Editor sources are listed directly in `seaengine/CMakeLists.txt`; reflection codegen globs
  `seaengine/src/**/*.h`.
- `.scratch/archive/editor-simulation-modes/spec.md` is **not implemented** (no `EditMode` /
  `SimulationController` in code; the toolbar still shows a disabled Simulating button).

### Asset hot reload (dev)

`seaengine/src/editor/io/resource_pipeline.*` owns an out-of-process `ncore-resourced.exe --ipc`
child and speaks the header-only NCD1 framed protocol (`server_protocol.h`, on binary stdio;
daemon logs stay on stderr). The editor does **not** link `ncore-tools`.

- Config keys under `Assets` (see `seaengine/misc/settings.cfg`): `enabled` (default false),
  `source_root` (`../../../../seaengine/data`), `output_root` (`data`; must match the runtime's
  `./data` mount), `compiler_path` (`ncore-resourcec.exe`), optional `db_path`,
  `workers` (1–16, default 2), `debounce_seconds` (default 0.15).
- Tool paths resolve against CWD then the executable dir; a relative source root resolves against
  CWD then the executable dir. `set_enabled(true)` spawns the daemon; `false`/`stop()` sends `QUIT`,
  polls while draining pipes, then terminates if needed.
- After `HELLO` and the first `SOURCES` frame, the pipeline sends `COMPILE_ALL { force = false }`
  once. `COMPILE_STARTED`/`COMPILE_FINISHED` maintain pending/in-flight state; each successful
  non-skipped finish checks `ResourceLoader::find(fs::Path("data/" + output))` and, if cached, calls
  `load(path, LoadMode::REFRESH)`. Skipped (up-to-date) results do not reload. Manifest-level
  state: failures set `last_ok = false`; `FATAL` sets the fatal flag; unexpected child exit clears
  state, disables the pipeline, and appends the last non-empty stderr line (4 KiB tail cap) to
  status. `compile(key)` / `reload_all()` request forced rebuilds.
- Assets panel lists plain source keys grouped by top-level directory, real source/output roots,
  watch toggle, recompile-all, per-key compile, status, and compiled entry.

### Resource descriptor sidecars (required)

Every compilable source needs a sibling `<source>.descriptor` file. There is no fallback or type
inference: a missing sidecar, missing/invalid `type`, wrong field type, or unregistered type fails
compilation (a missing type trips `NC_ASSERT_MSG` in `ResourceCompileContext`). Sidecars are
tools-only SJSON parsed with `parse_var()` into `ResourceCompileDescriptor`; they share the source
name plus `.descriptor` (not the compiled extension):

```sjson
type = "MaterialShader"                    // required; matches IResourceCompiler::get_resource_name()
version = 1                                // optional positive u32
compile_dependencies = ["shaders/x.slang"] // optional, source-root-relative (or absolute)
install_dependencies = ["data/..."]        // optional data/ fs::Path entries, copied to NCRS header
options = { flip_y = false }               // optional object merged into compiler options
// Extra top-level members are also merged into options (explicit options wins on collision).
```

Reserved keys: `type`, `version`, `compile_dependencies`, `install_dependencies`, `options`.
All compilable assets under `seaengine/data` have sidecars.
`shaders/water/water_common.slang` is include-only and intentionally has no sidecar; it is never
compiled as a root.

### Compiler pipeline (`ncore-tools` / `ncore-resourcec`)

- Classes: `IResourceCompiler`, `ResourceCompileContext`, `ResourceCompileDescriptor`,
  `ResourceCompileDatabase`, `ResourceCompileRegistry`. Compilers: `StbImageCompiler` (`Image`),
  `Texture2dCompiler` (`Texture2d`), `EnvironmentMapCompiler` (`EnvironmentMap`), `ShaderCompiler`
  (`Shader`), `MaterialShaderCompiler` (`MaterialShader`), `TrueTypeFontCompiler` (`Font`).
  Register new kinds in `ResourceCompilerRegistry` and `ncore/tools/common/src/CMakeLists.txt`.
- `ResourceCompileContext` owns path normalization, descriptor loading, dependency/hash tree
  construction, and physical output derivation: logical output `data/<relative>.<format>`;
  physical output `<output_root>/<relative>.<format>`. `fs::Path` lowercases paths. Source filename
  and extension are preserved and the compiled extension is appended:
  `shaders/water/fft_compute.slang.nshd`, `shaders/water/water.slang.nmts`,
  `shaders/post/bloom_prefilter.slang.nshd`, `shaders/ui/editor_canvas.slang.nmts`,
  `images/water.png.nimg`, `images/sea_foam.png.ntex`, `images/foo.hdr.ncem`, `fonts/foo.ttf.nfnt`.
- Combined hash (`ResourceCompileInfo::calculate_combined_hash()`): node-kind marker,
  `compiler_version`, descriptor version, raw `<source>.descriptor` bytes, source hash, and
  dependency hashes. `ResourceCompileContext::get_resource_hash()` returns it.
- Dependencies = descriptor `compile_dependencies` + compiler `get_additional_dependencies()` (Slang
  `#include` scan), normalized/deduped/cycle-checked. If a nested dependency has no sidecar (e.g.
  `water_common.slang`), it is hashed directly as a raw dependency node (marker `0`) with no error
  and no output; editing it invalidates exactly the roots that include it. Circular dependencies
  report the chain/error.
- `perform_up_to_date_check()` skips only when force is off, DB is open, record hash/output match,
  and physical output exists. `compile()` writes success (record + edges) or failure
  (`store_failure`, preserving edges where possible) records. Physical output is written by
  `save_resource()` using `ResourceFormatSaverBinary::serialize_resource()` + `std::ofstream`
  (creating parent directories). Do not add `save_physical` to the saver.
- DB is SQLite (`ncore/tools/common/external/sqlite3`): `compiled_resource(resource, output,
  source_hash)`, `compile_dependency(resource, path)`, `meta(key, value)`. Keys are lowercased
  source-root-relative; outputs are output-root-relative. Opening validates `schema_version = "1"`
  and `compiler_fingerprint` (exe size + mtime by default on Windows); changes clear compiled
  records while keeping dependency edges. `store()` evicts another record claiming the same output.
  Touching a file without content change does nothing; `--force` rebuilds.
- Hashing lives in `ncore/tools/common/include/ncore_tools/hashing/hash.h` as OOP/RAII (`Fnv1a64`),
  not free-function sprawl. Enum values use `SCREAMING_SNAKE_CASE`.

### `ncore-resourcec` CLI/worker

Flags: `--root`, `--outdir`, `--compile <file>`, `--db`, `--worker`, `--source-root` (default
`--root`), `--output-root` (default `--outdir`), `--compiler-fingerprint`, `--force`, `--quiet`.

- Non-worker requires `--compile` and source/output roots; prints `OK:`/`SKIP:`/`FAILED:` and sets
  the exit code. The compiler is selected by loading the sidecar and calling
  `ResourceCompilerRegistry::find_compiler(type)`.
- `--worker` requires `--db`, switches stdio to binary, and speaks `NCA1` frames (`worker_protocol.h`):
  `HELLO`, `COMPILE`, `RESULT`, `QUIT`. A detached stdin reader thread keeps the worker alive between
  requests; compiler diagnostics go to stderr (captured by the parent into `RESULT.diagnostics`).
- Worker invocations are started as `ncore-resourcec --worker --db <cache> --compiler-fingerprint <fp>`.

### `ncore-resourced` daemon/`--ipc`

Flags: `--root` (default `../../../../seaengine/data`), `--outdir` (default `data`), `--compiler`
(default `ncore-resourcec.exe`), `--db` (default `<outdir>/asset_cache.db`), `--workers` 1–16
(default 2), `--debounce` seconds (default 0.15), `--compile-all`, `--force`, `--ipc`, `--quiet`.

- Watches the source root, ignores the output root, scans only recognized extensions with a
  `.descriptor` sidecar, debounces/dedupes saves, and drives persistent
  `ncore-resourcec --worker` processes. A changed file queues itself plus every cached reverse
  dependency (`dependents_of`); sidecar changes map back to their source. If a top-level directory
  has no cache records yet, the first change scans it once to build the dependency graph; later
  edits use the narrow reverse-edge path. Deleting/renaming a source removes its record/output and
  re-queues dependents. Crashed workers are restarted up to 5 times; their in-flight record is
  erased and the request reported failed. On shutdown a busy worker's record is erased so partial
  outputs are never trusted.
- `--compile-all` requests every sidecar-backed source; the cache still skips up-to-date outputs.
- `--ipc` switches stdio to binary; `on_init()` writes `HELLO` and initial `SOURCES` and starts the
  stdin reader thread. Commands: `COMPILE`, `COMPILE_ALL`, `QUIT`. Events: `COMPILE_STARTED`,
  `COMPILE_FINISHED`, `SOURCES`, `FATAL` (init/watch failure; watcher stop emits `FATAL` and exits
  failure). `ResourceServer::init()` also queues `SOURCES_CHANGED`, so duplicate initial `SOURCES`
  frames are normal. `update(0.0)` is used in IPC mode; the server keeps its own steady clock.
- NCD1 frame format: `magic "NCD1" | u32 payload_size | payload`, payload starts with `u8 type`
  followed by little-endian fields (`u32 len + UTF-8` strings). `SERVER_PROTOCOL_VERSION = 1`,
  16 MiB payload cap; `ServerFrameReader` is incremental and resyncs on the magic.

### NCRS artifacts and runtime loading

- Wire layout (`resource_header.h`, `resource_format_binary.*`): `"NCRS"` magic, u32 container
  version (`CURRENT_VERSION = 1`), u32 resource type/format id, u32 resource version, u64 source
  hash, u32 install-dependency count, `[u16 len + path]*`, then payload to end-of-stream. There is
  no payload-size field and no v1/legacy read path — change the format and rebuild artifacts.
- `ResourceLoader::resolve_path()` accepts an exact compiled path when its extension matches a
  registered format and exists, otherwise appends `.<format-id>` to the full source path
  (`data/shaders/water/water.slang` → `.nmts`). Typed loads try only their format; untyped try
  all registered formats; raw loaders fall back to the original path. App load strings stay
  extensionless.
- `ResourceLoader` owns records (`path → header/state/handle`), `RIDPool` cache, reverse handles,
  install dependency loading before `READY`, `LoadEvent`/`ReloadEvent` queue, and in-place refresh
  (keeps record `READY` on failure). Do not restore `Scene::get_resource_loader()`; resolve the
  service from `get_app_ctx()->services`.
- `FileSystem` is loose-only: `Application::init()` mounts `./data` at `data/` and the user dir at
  `user/` (only `user/` writable). There is no `VirtualFileSystem`, `PackManifest`, `prefer_loose`,
  or pack mounting. `bundler.h/.cpp` stay untouched and excluded from the library build; pack
  generation is deferred.

## Conventions

- Components: `NC_COMPONENT_API(T)` in engine headers (exported) or `NC_COMPONENT(T)` for app-local
  structs; fields marked `NC_PROPERTY`; generated TUs register into `TypeDB` at CRT, `TypeDB::get()->initialize()` seeds the cache.
  Engine components live in `ncore/include/ncore/runtime/components.h`; app components in
  `seaengine/src/components.h` (or a header next to their subsystem).
- `NCAPI` on template classes is forbidden (`Ref<T>`, `PagedPool<T>`, `RIDPool<T>`,
  `RingBuffer<T>`, `SlotIterator`, `VectorClass` are header-only) — it breaks cross-module
  instantiation.
- New engine `.cpp` → `ncore/src/CMakeLists.txt`; new public headers → `ncore/include/CMakeLists.txt`
  (listed via `target_sources` for IDE visibility; include dir declared in `ncore/CMakeLists.txt`).
  New app sources → `seaengine/CMakeLists.txt`. New tool sources → the matching
  `ncore/tools/**/CMakeLists.txt`; public tool headers → `ncore/tools/common/include/CMakeLists.txt`.
- Includes: `<ncore/...>` for engine headers, quotes for same-directory/app headers.
- Parameters are snake_case prefixed `p_` (`p_foo`, `p_foo_bar`); private/protected members
  are snake_case prefixed `_` (`_foo`, `_foo_bar`, never `m_foo`); public reflected component
  fields stay unprefixed; types are `PascalCase`, functions `snake_case`, constants
  `UPPER_SNAKE`; enum values `SCREAMING_SNAKE_CASE`.
- Naming rules live in `.clang-tidy` (`readability-identifier-naming`). Run
  `.\scripts\tidy.ps1` to check changed lines only; `-All` audits the whole tree and
  `-Files <path>` audits one file. It uses the existing `build/windows/compile_commands.json`.
  Diagnostics from included vendored headers (e.g. `subprocess.h`, sqlite, memory) are pre-existing.
- Configuration belongs in `settings.cfg` read via `get_app_ctx()->config` — prefer adding a key
  over hard-coding. `settings.cfg` uses Simplified JSON (SJSON: bare keys, `=`, optional commas,
  `//` comments), parsed by nflibs. Water keys live in the `Water` block, with per-cascade
  `Cascade0`…`Cascade3` blocks; editor asset pipeline keys live under `Assets`. It is addressed
  through `FileSystem` as `user/settings.cfg` (`ConfigFile::load`/`save` take `fs::Path`; only
  `user/` is writable). `seaengine/misc/settings.cfg` is the template, not auto-installed.
- Shaders: Slang (`.slang`) under `seaengine/data/shaders/` with required `<name>.slang.descriptor`
  sidecars; compiled loosely to `<name>.slang.nshd` (shader) or `<name>.slang.nmts` (material
  shader) under the output `data/shaders/...` tree. Layout: `shaders/materials/` (spatial material
  shaders), `shaders/water/` (water surface + FFT compute + common), `shaders/post/` (post shaders),
  `shaders/ui/` (canvas UI materials), `shaders/tests/` (compute shader smoke test). Slang search
  path is `shaders`; quoted `#include`s are scanned for compilation dependencies. Include-only shaders such
  as `water_common.slang` need no sidecar and are raw-hashed by dependents. Material structs select
  their PSO render-target format with `[ColorFormat(n)]` (`2 = RGBA8_UNORM_SRGB` default,
  `3 = RGBA16F` for HDR passes); `MaterialShader` serialization version is 2 after adding
  `color_format`, so recompile `.nmts` artifacts when the toolchain changes. Post compute shaders
  (`post/fog`, `post/bloom_prefilter`, `post/bloom_blur`) are plain `Shader` resources (`.nshd`)
  dispatched via `RenderDevice::compute_pass()`; renderers own their offscreen targets
  (`GpuRenderTarget`) and `Compositor` only composes passes. The full-resolution fog pass runs
  before bloom/tonemap, excludes sky pixels via cleared depth (`skybox` is compiled with
  `DepthWrite(0)`), and keeps the skybox's own horizon haze. The water surface is a spatial
  premultiplied transparent material drawn by `SpatialRenderer`, not a post pass; its aerial fog
  comes from `post/fog.slang`.

## Safe editing rules

- Do not edit `build/`, vendored externals, or `legacy/`.
- Add new files to the correct CMake list (see above); a file that is not listed is not compiled.
- Use `Scene::queue_destroy_node()` for node destruction; never destroy entities mid-iteration.
- Destroy a node's cached child query (`EcsWorld::destroy_query(name)`) before destroying the node
  when you own a cached query.
- Do not add backward-compatibility read paths for NCRS/descriptors or resurrect old tool names
  (`ncore-assetc`, `ncore-assetd`); formats were replaced outright.
- Run `cmake --preset windows` only when the configure stamp is stale.
- Keep docs in sync: if you change mode selection, targets, paths, or the resource/render boundary,
  update `AGENTS.md` / `docs/architecture.md` in the same change.

## Known issues / gotchas

- **Debug forces editor mode** (see Modes). Don't "fix" it by editing `main.cpp` unless asked;
  it is a deliberate temporary default.
- **World precision is float-only.** `CameraComponent` in `MainScene` uses a large far plane and
  the water clipmap reaches ~450 km, so jitter/z-fighting are expected at range. The fix direction is
  recorded in `docs/adr/0001-world-precision.md`; don't paper over it with per-system hacks.
- **Entity deletion during iteration**: Flecs locks entities referenced by active queries; combine
  with the child-query rule above.
- **`get_child_count()` iterates all children** via the child query — avoid in tight loops; fine
  for editor trees.
- **`ecs_children()` vs `ecs_query_next()`**: `EcsTableIterator::operator++()` only calls
  `ecs_query_next()`. Never wrap `ecs_children()` iterators in `EcsTableIterator`.
- **Flecs DSL and numeric IDs**: expression strings can't resolve bare numeric entity ids (e.g.
  `(ChildOf, 554)`). Use the programmatic builder (`.with_pair(EcsChildOf, id)`) instead.
- **RID registration**: `rid.h` is included before `NSTRUCT_V` is defined in `types.h`, so `RID` is
  registered manually in `TypeDB::get()->initialize()`.
- **`map_size` must match `MAX_MAP_SIZE`** in the FFT shaders (`fft_compute`, `transpose`,
  `fft_unpack`); changing one without the other silently corrupts the wave sim.
- **Loop variables**: table iteration requires `for (auto& it : query)` (move-only cursor); entity
  iteration yields copies (`for (auto ctx : query.entities())`).
- **Sidecar is mandatory**: missing `<source>.descriptor` fails compilation; no inference or
  standalone raw compile. Include-only dependencies are the only sidecar-less files, and only when
  referenced by another resource.
- **`generate_headers_reflection` for tools**: `ncore-tools` runs reflection over
  `ncore/tools/common/`; new tool headers using reflection macros must be in the build's header
  glob/sources or generated `.gen.cpp` won't include them. `ncore-resourced` also runs its own
  reflection pass over `ncore/tools/resource_server`.
- **Shaders are not in the graph.** graphify does not parse `.slang`. Shader questions start at
  `seaengine/data/shaders/` and `ncore/shaders/`.
- **Knowledge graph is local.** `graphify-out/` is gitignored. If `graph.json` is missing, rebuild
  from the repo root with `graphify extract . --backend gemini` (`GEMINI_API_KEY` required) or
  `graphify update .` for code-only. `.graphifyignore` excludes vendored trees; do not scan
  `external/` or `legacy/`.

## Verification (build-only)

There is no automated test suite wired up at the repo root. Verification is build + smoke:

```powershell
cmake --build --preset windows-debug
# Release (Explore Mode) smoke:
.\build\windows\bin\Release\SeaEngine.exe
# Editor smoke:
.\build\windows\bin\Debug\SeaEngine_d.exe --editor
```

- Explore: main free-cam works, ocean clipmap follows the camera, skybox renders, no seams/popping
  at the horizon.
- Editor: dockspace + viewport + scene tree + inspector + assets panels appear; selecting a node
  shows components; gizmos respond. Enabling `Assets.enabled` in user config spawns
  `ncore-resourced.exe --ipc`; Assets panel shows source keys and compile status.
- Toolchain smoke: `ncore-resourced.exe --root ../../../../seaengine/data --outdir data --compile-all`
  or the editor pipeline compiles all sidecar-backed sources; a warm run skips up-to-date outputs;
  editing an included shader rebuilds only its dependents.
- Watch logs for `ERROR`/`FATAL` and (when ASAN is enabled) any sanitizer output.

## Working tree notes (2026-12-22)

The resource-toolchain rewrite (compiler context/descriptors, `ncore-resourcec`, `ncore-resourced`,
editor `AssetPipeline` IPC client, `.descriptor` sidecars, NCRS/FS collision) is implemented in the
working tree and may be uncommitted. Check `git status` before assuming descriptions match commit
history. See `.scratch/resource-toolchain-wiring.md` for the implementation record.

## Agent skills and hooks

- Issue/spec tracker: markdown under `.scratch/` (see `docs/agents/issue-tracker.md`). Archived
  specs live under `.scratch/archive/` — historical context only, never instructions to restore APIs.
- Domain docs: `GLOSSARY.md` at the root and `docs/adr/`. Use their vocabulary and surface ADR
  conflicts explicitly.
- Repo-level agent personas and boundary instructions live in `.github/agents/` and
  `.github/instructions/`.
- `.github/hooks/block-restricted-paths.ps1` denies writes under `build/`, `ncore/external/`,
  `seaengine/external/`, and `legacy/`.

## graphify

This project has a knowledge graph at graphify-out/ with god nodes, community structure, and cross-file relationships.

When the user types `/graphify`, invoke the `skill` tool with `skill: "graphify"` before doing anything else.

Rules:
- For codebase questions, first run `graphify query "<question>"` when graphify-out/graph.json exists. Use `graphify path "<A>" "<B>"` for relationships and `graphify explain "<concept>"` for focused concepts. These return a scoped subgraph, usually much smaller than GRAPH_REPORT.md or raw grep output.
- Dirty graphify-out/ files are expected after hooks or incremental updates; dirty graph files are not a reason to skip graphify. Only skip graphify if the task is about stale or incorrect graph output, or the user explicitly says not to use it.
- If graphify-out/wiki/index.md exists, use it for broad navigation instead of raw source browsing.
- Read graphify-out/GRAPH_REPORT.md only for broad architecture review or when query/path/explain do not surface enough context.
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).
