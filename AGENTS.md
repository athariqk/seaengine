# AGENTS.md

Guidance for AI coding agents working in this repository.

SeaEngine is a pre-alpha ocean exploration sandbox. The engine (`ncore`) is a reusable C++20
library; the app (`seaengine`) is one executable that runs either the immersive **Explore Mode** or
the in-binary **editor**.

Companion docs — read them instead of guessing:

| Doc | Contents |
|---|---|
| `docs/architecture.md` | Module map, dependency rules, frame flow, water pipeline, where to add things |
| `GLOSSARY.md` | Canonical vocabulary (clipmap, cascade, prepare, descriptor, world cell, …) |
| `docs/adr/` | Architecture decisions (see `0001-world-precision.md`) |
| `docs/agents/issue-tracker.md` | Spec/issue conventions under `.scratch/` |
| `docs/agents/domain.md` | How skills consume `GLOSSARY.md` + ADRs |
| `docs/seaengine-vision.md` | Product vision and priorities |

## Repository at a glance

```
ncore/        Engine library (nc::), shared ncore.dll / ncore_d.dll; vendored deps in ncore/external/
seaengine/    App (sea::), target `seaengine`; editor in seaengine/src/editor/, water in src/water/
tools/        cppreflector (RTTI codegen), assetc (compiles source folders into .pak)
scripts/      Build helpers invoked from CMake (reflection codegen, asset pipeline)
legacy/       Archived prototypes (eons-game, premake). NOT built — do not add features here.
docs/         Vision, architecture, ADRs, agent docs
.scratch/     Specs and issue tickets (archived specs under .scratch/archive/)
```

## First reads

If `graphify-out/graph.json` exists, run `graphify query` for the question before opening this list.

1. `ncore/include/ncore.hpp` — umbrella header, shows every public include
2. `ncore/include/ncore/application.h` — `Application`, `AppDesc`, lifecycle
3. `ncore/include/ncore/app_context.h` — `AppContext`: services, config, app desc
4. `ncore/include/ncore/runtime/scene.h` — `Scene`: default `IGameWorld`, plugin registration
5. `ncore/include/ncore/runtime/node.h` — `Node`: thin wrapper over an ECS entity
6. `ncore/include/ncore/runtime/ecs/ecs_world.h` — `EcsWorld` (Flecs wrapper)
7. `ncore/include/ncore/runtime/ecs/ecs_system.h` — `EcsSystemBuilder`, phases, ordering
8. `ncore/include/ncore/runtime/ecs/ecs_query.h` — `EcsTableIterator`, `EcsIterState`, `EcsQueryBuilder`
9. `ncore/include/ncore/runtime/components.h` — engine components (`Transform3DComponent`, …)
10. `ncore/include/ncore/types/types.h` — RTTI (`NSTRUCT_V`, `NCLASS`, `NC_COMPONENT`, `NC_PROPERTY`)
11. `ncore/include/ncore/runtime/resources/mesh.h` (+ `material.h`, `image.h`, `shader.h`) — resource model
12. `ncore/include/ncore/runtime/io/resource_loader.h` — disk cache + `.pak` mount via PackManifest
13. `ncore/include/ncore/services/service.h`, `servicedb.h`, `services/video/render_service.h`
14. `seaengine/main.cpp` — entry point, `--editor` flag, Debug override
15. `seaengine/src/main_scene.cpp` — how the app scene is assembled (camera, skybox, water, editor)
16. `seaengine/src/water/` — `water_sim`, `water_mesh` (clipmap), `wave_generator` (JONSWAP + FFT)
17. `seaengine/src/editor/editor_bootstrap.h` + `editor.h` — editor entry points
18. `seaengine/CMakeLists.txt` — source list, vendored externals, reflection glob
19. `ncore/src/CMakeLists.txt`, `ncore/include/CMakeLists.txt` — engine source/header lists

## Build and run (Windows)

Presets use **Ninja Multi-Config**: one configure per platform, with Debug and Release sharing a
build tree. `Dist` keeps its own tree because `NCORE_STATIC_DEPS` is a configure-time switch.

```powershell
# Configure (only when the preset/cache is stale)
cmake --preset windows

# Build Debug (default config; pulls ncore + asset_pipeline)
cmake --build --preset windows-debug
# equivalent: ninja -C build/windows seaengine

# Build Release
cmake --build --preset windows-release
# equivalent: ninja -C build/windows -f build-Release.ninja seaengine

# Engine only (fast loop while editing ncore)
cmake --build --preset windows-debug --target ncore

# Dist (static deps, separate tree)
cmake --preset windows-dist
cmake --build --preset windows-dist
```

Output: `build/windows/bin/Debug/` and `build/windows/bin/Release/`. Debug builds use
`DEBUG_POSTFIX "_d"` for the app and the engine only:

```
seaengine_d.exe   ncore_d.dll   assetc.exe   cppreflector.exe
```

Run:

```powershell
.\build\windows\bin\Debug\seaengine_d.exe            # editor in Debug (see below)
.\build\windows\bin\Debug\seaengine_d.exe --editor   # explicit
.\build\windows\bin\Release\seaengine.exe            # Explore Mode
```

### Modes

- **Explore Mode** — immersive free-cam sandbox, no authoring UI. Selected by **not** passing
  `--editor`.
- **Editor mode** — `--editor`. Boots `sea::editor::bootstrap_editor()`; panels, dockspace,
  scene tree, inspector, assets, console.
- **Debug builds force editor mode on** (`seaengine/main.cpp:39-41`, `#if defined(DEBUG)` sets the
  flag). This is intended for now: Explore Mode requires a Release/Dist build. There is no in-app
  mode toggle yet.

### Build targets

| Target | What it is |
|---|---|
| `seaengine` | The app executable (includes editor sources) |
| `ncore` | Engine shared library |
| `cppreflector` | Build-time RTTI code generator |
| `assetc` | Build-time asset compiler |
| `asset_pipeline` | Custom target (builds by default) that compiles assets; `seaengine` depends on it |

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
cmake --build --preset windows-asan
```

- Requires `find_package(LLVM)`; Debug then uses the release CRT (`/MD`) because clang-cl rejects
  `/MDd` with `/fsanitize=address`.
- `clang_rt.asan_dynamic-x86_64.dll` is copied next to the executable when available.
- Under ASAN (`NCORE_ASAN`), mimalloc is bypassed: `new`/`delete` use the ASAN-tracked CRT and
  `memalloc*` route to `malloc`/`free` (`ncore/src/core/memory.cpp`).
- Windows has no LeakSanitizer, so `ncore/src/core/asan_leaks.cpp` installs malloc/free hooks and
  prints a leak report at exit, grouped by allocation stack and symbolized via dbghelp. The live
  set is sharded (32 shards) so allocations on one thread (render, asset import) do not serialize
  on a process-wide lock.
- ASAN is tuned for interactive use: `ncore/include/ncore/core/asan_defaults.h` exports
  `__asan_default_options` from each **executable** (the sanitizer only looks the symbol up in the
  main module) with `malloc_context_size=2:quarantine_size_mb=32:thread_local_quarantine_size_kb=512`.
  With the stock `malloc_context_size=30` a `water.slang` compile costs ~7–9 s CPU here; the tuned
  defaults bring it to ~1.5–2 s, which is what keeps editor shader hot reload usable.
- Environment wins over those defaults, so a dedicated hunt can still ask for full stacks:
  `ASAN_OPTIONS=malloc_context_size=20:fast_unwind_on_malloc=0` plus
  `ASAN_SYMBOLIZER_PATH=<llvm>/llvm-symbolizer.exe` (set automatically in the VS debugger
  environment for the `seaengine` target).

## Logs and crash diagnosis

- App log: `build\windows\bin\Debug\logs\seaengine.log` (path/level from `[Log]` in
  `settings.cfg`; `level` is numeric: 0 trace … 5 critical, `overrides = channel:level`).
- Debug builds add a `Debug` log level; check `ERROR`/`FATAL`/`sentinel`/`assert` first.

```powershell
Get-Content "build\windows\bin\Debug\logs\seaengine*.log" -Wait -Tail 20
Select-String -Path "build\windows\bin\Debug\logs\*.log" -Pattern "ERROR|FATAL|sentinel|assert"
```

## Architecture in brief

Dependency direction (enforced by review; see `docs/architecture.md` for the full map):

```
seaengine (app + editor)  →  ncore/runtime  →  ncore/services  →  ncore/{core,structs,types,utils}
                                        ↗  backends (diligent, flecs, sdl, slang, stb, truetype)
```

- `ncore/services/**` must **not** include `ncore/runtime/**`. Sole exception: offline asset
  compilers (`services/io/asset_compiler.h`, documented in-file).
- `ncore` must never include or link `seaengine`.
- Vendored trees (`ncore/external/**`, `seaengine/external/**`) are read-only.

Startup / frame:

- `Application::init()` → services (`WindowService`, `EventBus`, `InputService`, `RenderService`,
  `AudioService`, `AssetService`).
- `create_world()` → `MainScene`; `Scene::on_enter()` adds `AppDesc` + `ConfFile` singletons,
  registers `register_core_plugin` / `register_video_plugin` / `register_inputs_plugin` /
  `register_debug_plugin`, then `finalize_ordering()`, then `on_ready()`.
- Per frame: `Scene::on_variable_update(dt)` processes queued destroys and calls
  `ecs_world.progress(dt)`.
- Phases: `INIT`, `PRE_FRAME`, `PRE_UPDATE`, `FIXED_UPDATE`, `UPDATE`, `POST_UPDATE`, `POST_FRAME`.
- Editor mode is consumed in `MainScene::on_ready()` → `bootstrap_editor`; `on_exit()` →
  `shutdown_editor`.

Resource → renderer:

- `IResource::prepare(Scene&)` is a pull: it builds a neutral descriptor (`MeshUploadDesc`,
  `Texture2DDesc`, `TextureCubeDesc`, `MaterialCreateDesc`, `ShaderProgramDesc`) and calls
  `RenderService`. The renderer never sees resource types.
- Components hold `Ref<T>` resources; `Ref<T>` fields persist as path/RID tags, never pointer bytes.
- `get_revision()` bumps on rebuild; `prepare()` is idempotent and main-thread only.

Texture colour space:

- Uploaded textures are **sRGB-encoded LDR RGBA8** (`RGBA8_UNORM_SRGB`). The camera target is also
  `RGBA8_UNORM_SRGB`, so decode-on-sample + encode-on-write is an identity round trip: the source
  bytes must already be sRGB.
- `assetc` normalizes at import (`load_image_rgba8_srgb`, `stb_image_load.*`): 16-bit sources are
  decoded at full precision and linear-light PNGs (ICC/gAMA, e.g. Poly Haven's "Linear sRGB"
  profiles) are encoded to sRGB. Anything constructing an `Image` outside `assetc` must encode.

## Editor module

- Location: `seaengine/src/editor/` (always compiled into the `seaengine` target; no separate
  library or executable).
- Structure: `editor.*` (shell), `editor_factory`, `editor_selection`, `editor_components`,
  `editor_bootstrap`, plus `panels/`, `inspector/` (property grid + drawers + widgets + plugins),
  `io/` (asset database, importer, thumbnails), `plugins/gui_plugin` (ImGui service), `fs/`,
  `backends/imgui/`.
- Editor sources are listed directly in `seaengine/CMakeLists.txt`; reflection codegen globs
  `seaengine/src/**/*.h`.
- `.scratch/archive/editor-simulation-modes/spec.md` is **not implemented** (no `EditMode` /
  `SimulationController` in code; the toolbar still shows a disabled Simulating button).

## Conventions

- Components: `NC_COMPONENT_API(T)` in engine headers (exported) or `NC_COMPONENT(T)` for app-local
  structs; fields marked `NC_PROPERTY`; generated TUs register into `TypeDB` at CRT, `TypeDB::initialize()` seeds the cache.
  Engine components live in `ncore/include/ncore/runtime/components.h`; app components in
  `seaengine/src/components.h` (or a header next to their subsystem).
- `NCAPI` on template classes is forbidden (`Ref<T>`, `PagedPool<T>`, `RIDPool<T>`,
  `RingBuffer<T>`, `SlotIterator`, `VectorClass` are header-only) — it breaks cross-module
  instantiation.
- New engine `.cpp` → `ncore/src/CMakeLists.txt`; new public headers → `ncore/include/CMakeLists.txt`
  (listed via `target_sources` for IDE visibility; include dir declared in `ncore/CMakeLists.txt`).
  New app sources → `seaengine/CMakeLists.txt`.
- Includes: `<ncore/...>` for engine headers, quotes for same-directory/app headers.
- Parameters are prefixed `p_`; members are plain names (no `m_`); types are `PascalCase`,
  functions `snake_case`, constants `UPPER_SNAKE`.
- Configuration belongs in `settings.cfg` read via `get_app_ctx()->config` — prefer adding a key
  over hard-coding. Water keys live under `[Water]` / `[Water.Cascade*]`.
- Shaders: Slang (`.slang`) under `seaengine/data/shaders/`; compiled into `shaders.pak` as `.nshd`.
  Slang `#include` resolves against the data root via assetc `--search-root`.

## Safe editing rules

- Do not edit `build/` or the vendored externals.
- Add new files to the correct CMake list (see above); a file that is not listed is not compiled.
- Use `Scene::queue_destroy_node()` for node destruction; never destroy entities mid-iteration.
- Destroy a node's cached child query (`EcsWorld::destroy_query(name)`) before destroying the node
  when you own a cached query.
- Run `cmake --preset windows` only when the configure stamp is stale.
- Keep docs in sync: if you change mode selection, targets, paths, or the resource/render boundary,
  update `AGENTS.md` / `docs/architecture.md` in the same change.

## Known issues / gotchas

- **Debug forces editor mode** (see Modes). Don't "fix" it by editing `main.cpp` unless asked;
  it is a deliberate temporary default.
- **World precision is float-only.** `CameraComponent` in `MainScene` uses `z_far = 500000` and the
  water clipmap reaches ~450 km, so jitter/z-fighting are expected at range. The fix direction is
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
  registered manually in `TypeDB::initialize()`.
- **`map_size` must match `MAX_MAP_SIZE`** in the FFT shaders (`fft_compute`, `transpose`,
  `fft_unpack`); changing one without the other silently corrupts the wave sim.
- **Loop variables**: table iteration requires `for (auto& it : query)` (move-only cursor); entity
  iteration yields copies (`for (auto ctx : query.entities())`).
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
.\build\windows\bin\Release\seaengine.exe
# Editor smoke:
.\build\windows\bin\Debug\seaengine_d.exe --editor
```

- Explore: main free-cam works, ocean clipmap follows the camera, skybox renders, no seams/popping
  at the horizon.
- Editor: dockspace + viewport + scene tree + inspector + assets panels appear; selecting a node
  shows components; gizmos respond.
- Watch the log for `ERROR`/`FATAL` and (when ASAN is enabled) any sanitizer output.

## Current WIP (2026-11-09)

The working tree has uncommitted changes; treat them as in-flight, not as settled design:

- Modified: `ncore/include/ncore/app_context.h`, `runtime/components.h`,
  `runtime/io/resource_loader.h`, `services/video/window_service.h`,
  `src/runtime/io/resource_loader.cpp`, `src/runtime/scene_plugins.cpp`,
  `src/services/video/window_service.cpp`, `seaengine/src/editor/editor.cpp`,
  `seaengine/src/editor/plugins/gui_plugin.cpp`, `seaengine/src/main_scene.cpp`,
  `tools/cppreflector/ast_visitor.cpp`.
- Untracked: `seaengine/src/components.h` (`PlayerFlyCamComponent`).

Check `git status` before assuming the descriptions above match the tree exactly.

## Agent skills and hooks

- Issue/spec tracker: markdown under `.scratch/` (see `docs/agents/issue-tracker.md`). Archived
  specs live in `.scratch/archive/` — historical context only, never instructions to restore APIs.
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
