# GLOSSARY

Shared vocabulary for SeaEngine. Use these terms exactly in code, docs, issues, and commit
messages; don't drift to synonyms (e.g. don't write "world cell" as "sector" or "tile" as "chunk"
unless the entry says so).

Markers: **(engine)** = `ncore`, **(app)** = `seaengine`, **(proposed)** = agreed direction, not
implemented yet.

## Repository

| Term | Meaning |
|---|---|
| **ncore** | The engine library: `ncore/`, shared library `ncore.dll` / `ncore_d.dll`, namespace `nc`. Generic and reusable; must never depend on `seaengine/`. |
| **seaengine** | The application: `seaengine/`, single executable `seaengine_d.exe` (Debug) / `seaengine.exe`. Contains the ocean sandbox, the editor module, and the water simulation. Namespace `sea::`. |
| **legacy** | `legacy/` — archived prototype projects (`eons-game`, premake files). **Not built.** Don't add features here. |
| **tools** | Build-time tooling: `tools/cppreflector` (RTTI codegen), `tools/assetc` (compiles a source folder into a `.pak`). |
| **asset pipeline** | CMake target `asset_pipeline`: each top-level folder under `seaengine/data/` becomes `${BIN_DIR}/data/<folder>.pak`; writes `manifest.txt`. Raw originals never ship. |
| **vendor** | Committed third-party trees: `ncore/external/` (Diligent, flecs, SDL3, Slang, stb, …) and `seaengine/external/` (ImGui, ImGuizmo, FreeType). Read-only. |

## Engine runtime **(engine)**

| Term | Meaning |
|---|---|
| **Application** | `nc::Application` — owns app context, services, and the `IGameWorld`; lifecycle `init()` → `run()` → `finish()`. |
| **IGameWorld** | Interface implemented by the game; `Scene` is the default implementation. |
| **Scene** | `nc::Scene` — owns `EcsWorld`, `NodePool` and the root `Node`. Lifecycle: `on_enter()` (engine plugins) → `on_ready()` (game hook) → per-frame `on_variable_update(dt)` → `on_exit()`. |
| **Node** | `nc::Node` — thin wrapper over one ECS entity; parent/child API and component access. |
| **ECS / EcsWorld** | The Flecs-backed world (`nc::EcsWorld`). Systems, queries, observers, singletons; ticked by `progress(dt)`. |
| **phase** | `EcsSystemPhase`: `INIT`, `PRE_FRAME`, `PRE_UPDATE`, `FIXED_UPDATE`, `UPDATE`, `POST_UPDATE`, `POST_FRAME`. Order within a phase is fixed by `finalize_ordering()`. |
| **system** | A registered ECS system built through `EcsSystemBuilder` (`.with<T>()`, `.in(phase)`, `.order(n)`, `.each(fn)` / `.run(fn)`). |
| **query** | `EcsQueryBuilder` + iteration: `for (auto& table : query)` (table-level, `EcsTableIterator`) or `for (auto state : query.entities())` (entity-level, `EcsIterState`). |
| **singleton** | One-instance ECS component, e.g. `AppDesc`, `ConfFile`, `TimeComponent`. |
| **Ref<T>** | `nc::Ref<T>` — intrusive ref-counted handle for `RefCounted`/`IResource` objects. The one handle type stored in components and persisted by archives. |
| **RID** | 64-bit opaque GPU/backend handle (`nc::RID`). Never persisted, never serialized. |
| **RTTI / TypeDB** | The reflection layer: `NSTRUCT_V` / `NCLASS` / `NC_COMPONENT(_API)` + `NC_PROPERTY` fields. Headers look up; generated TUs construct `RecordInfo` / `ObjectClass` at CRT; `TypeDB::initialize()` seeds the cache. Drives the inspector, archives, and `Material` params. |
| **ServiceDB** | Service locator: `context.services.provide<T>()` / `resolve<T>()`. Services implement `IService`. |
| **AppContext** | `nc::AppContext` — `AppDesc`, `ConfFile` config, `ServiceDB`, resource loader. Reachable from a `Scene` via `get_app_ctx()`. |

## Resources & rendering **(engine)**

| Term | Meaning |
|---|---|
| **IResource** | Base of `Mesh`, `Image`, `CubeMap`, `Material`, `Shader`/`MaterialShader`, `AudioClip`, `Font`. Owns CPU data **and** drives its live representation via `prepare(Scene&)` / `release()` (pull model). |
| **prepare()** | Idempotent, main-thread materialization of a resource's backend representation; returns its `RID` (or invalid). Consumers call it at first use; `get_revision()` bumps on rebuild. |
| **ResourceLoader** | Disk cache: `load<T>(path)`, `find(path)`, `get(rid)`, `unload_*`. Mounts `.pak` files from `data/manifest.txt` via `PackManifest`. |
| **ResourcePack** | Opaque `.pak` container (libzip). `save`/`load` by inside-pack entry name. |
| **PackManifest** | Mount table built from `data/manifest.txt` (only source of truth). |
| **descriptor** | Backend-neutral POD input to `RenderService` (`MeshUploadDesc`, `Texture2DDesc`, `TextureCubeDesc`, `MaterialCreateDesc`, `ShaderProgramDesc`, `AudioStreamDesc`). Resources build these; the renderer never sees resource types. |
| **RenderService / RenderStorage** | Public renderer facade / internal RID pools + PSO cache. `RenderStorage` knows nothing about resources. |
| **SPATIAL / CANVAS** | `RenderType` — world-space geometry vs screen-space UI geometry. |
| **device revision** | Counter bumped on renderer shutdown/API change; resources compare it to avoid releasing RIDs after the service is gone. |
| **layering rule** | `ncore/services/**` may include `core/**`, `structs/**`, `types/**`, `utils/**` and other `services/**` — **never** `runtime/**`. Sole documented exception: the offline asset compilers (`services/io/asset_compiler.h`). |

## Ocean / world **(app)**

| Term | Meaning |
|---|---|
| **Explore Mode** | The default experience: immersive free-cam sandbox, no authoring UI. Selected by the absence of `--editor` **in non-Debug builds only** (Debug forces editor — see AGENTS.md). |
| **Editor mode** | Authoring UI inside the same binary: `--editor`, boots `sea::editor::bootstrap_editor()`. |
| **MainScene** | `sea::MainScene` — the app's `Scene`: fly camera, skybox, water, editor bootstrap. |
| **PlayerFlyCam** | Free-cam component + `Flycam_Mover` system (6DOF, wheel-speed). |
| **water clipmap** | Camera-centred, multi-level LOD grid for the ocean surface (`create_water_clipmap`). Level 0 quad = `base_spacing` (3.5 m); horizon ≈ 450 km. The mesh follows the camera on the XZ plane and is Y-locked. |
| **level** | One clipmap LOD ring. Each level doubles spacing; `chunk_cells` splits a level into vertex-generation blocks. |
| **chunk** | Vertex-generation block inside a clipmap level. It does not currently create a separate draw/cull layer. |
| **morph transition** | Vertex-blend zone where one clipmap level fades into the next (`morph_transition_width`), hiding LOD seams. |
| **horizon fade** | Distance fade of the water surface into fog/haze. |
| **wave cascade** | One JONSWAP spectrum + FFT resolution band (`[Water.Cascade*]` in `settings.cfg`). 4 cascades by default. |
| **WaveGenerator** | GPU wave sim: JONSWAP spectrum → Stockham FFT → displacement + normal maps (port of 2Retr0/GodotOceanWaves). |
| **displacement / normal map** | The two textures `WaveGenerator` produces each tick; consumed by `water.slang`. |
| **whitecap / foam** | Wave-height-derived foam mask, tinted by `foam_color`. |
| **absorption** | Beer–Lambert per-channel extinction (1/m) controlling underwater colour falloff. |
| **bathymetry** | Seabed height field. **(proposed)** — no terrain/heightmap exists in code today. |
| **depth zone** | Pelagic band (epipelagic → hadal) used to drive light, fog, and audio. **(proposed)** |
| **world cell** | Fixed-size, deterministic world partition that streams content independent of the floating origin. **(proposed)** |
| **site** | An authored point of interest placed in a world cell (vent field, wreck, reef). **(proposed)** |

## Workflow

| Term | Meaning |
|---|---|
| **spec** | `.scratch/<effort>/spec.md` — design/implementation plan. Only treated as live if its `Status:` says so; archived specs live under `.scratch/archive/`. |
| **issue** | `.scratch/<effort>/issues/NN-<slug>.md` — one ticket per file. See `docs/agents/issue-tracker.md`. |
| **ADR** | `docs/adr/NNNN-<slug>.md` — an accepted architectural decision. Contradicting an ADR requires reopening it, not silently ignoring it. |
