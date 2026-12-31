# GLOSSARY

Shared vocabulary for SeaEngine. Use these terms exactly in code, docs, issues, and commit
messages; don't drift to synonyms (e.g. don't write "world cell" as "sector" or "tile" as "chunk"
unless the entry says so).

Markers: **(engine)** = `ncore`, **(tools)** = `ncore/tools`, **(app)** = `seaengine`,
**(proposed)** = agreed direction, not implemented yet.

## Repository

| Term | Meaning |
|---|---|
| **ncore** | The engine library: `ncore/`, shared library `ncore.dll` / `ncore_d.dll`, namespace `nc`. Generic and reusable; must never depend on `seaengine/` or `ncore-tools`. |
| **seaengine** | The application: `seaengine/`, single executable `SeaEngine.exe` (Release) / `SeaEngine_d.exe` (Debug). Contains the ocean sandbox, the editor module, and the water simulation. Namespace `sea::`. |
| **ncore-tools** | The shared toolchain library under `ncore/tools/common/` (target `ncore-tools`, namespace `nc::tools`). Links `ncore`; holds the compile context/descriptor/cache, compilers, hashing, watcher, and IPC protocols. |
| **ncore-resourcec** | Resource compiler CLI (`ncore/tools/resource_compiler/`) and persistent `--worker` process speaking `NCA1` frames. |
| **ncore-resourced** | Resource watcher daemon (`ncore/tools/resource_server/`) driving `ncore-resourcec --worker` processes, with `--ipc` mode serving the editor over `NCD1` frames. |
| **legacy** | `legacy/` — archived prototype projects (`eons-game`, premake files). **Not built.** Don't add features here. |
| **tools** | Build/codegen tooling: `tools/reflector` (`ncore-reflector`, RTTI codegen). Build helpers invoked from CMake/PowerShell live in `scripts/` (`generate_reflection.py`, `resbuild.py`, `tidy.ps1`, …); the resource toolchain lives in `ncore/tools/`. |
| **asset pipeline** | Loose-only asset compile + editor hot reload: `ncore-resourced --ipc` (spawned by `seaengine/src/editor/io/resource_pipeline.*`) compiles sidecar-backed sources to `data/` and the editor refreshes cached resources in place. Pack generation (`data/*.pak`) is deferred. |
| **vendor** | Committed third-party trees: `ncore/external/` (Diligent, flecs, SDL3, Slang, stb, PhysicsFS, …), `ncore/tools/common/external/` (sqlite3, stb, libzip, subprocess), and `seaengine/external/` (ImGui, ImGuizmo, FreeType). Read-only. |

## Engine runtime **(engine)**

| Term | Meaning |
|---|---|
| **Application** | `nc::Application` — owns app context, services, and the `IGameWorld`; lifecycle `init()` → `run()` → `finish()`. |
| **IGameWorld** | Interface implemented by the game; `Scene` is the default implementation. |
| **Scene** | `nc::Scene` - owns `EcsWorld`, `NodePool` and the root `Node`. `on_ready()` registers the core/input/audio/debug plugins, bootstraps systems, ensures the root node, and finalizes ordering; then the game hook builds content (the app registers its own video plugin and finalizes ordering again). Per-frame `on_variable_update(dt)` → `on_exit()`. |
| **Node** | `nc::Node` — thin wrapper over one ECS entity; parent/child API and component access. |
| **ECS / EcsWorld** | The Flecs-backed world (`nc::EcsWorld`). Systems, queries, observers, singletons; ticked by `progress(dt)`. |
| **phase** | `EcsSystemPhase`: `INIT`, `PRE_FRAME`, `PRE_UPDATE`, `FIXED_UPDATE`, `UPDATE`, `POST_UPDATE`, `POST_FRAME`. Order within a phase is fixed by `finalize_ordering()`. |
| **system** | A registered ECS system built through `EcsSystemBuilder` (`.with<T>()`, `.in(phase)`, `.order(n)`, `.each(fn)` / `.run(fn)`). |
| **query** | `EcsQueryBuilder` + iteration: `for (auto& table : query)` (table-level, `EcsTableIterator`) or `for (auto state : query.entities())` (entity-level, `EcsIterState`). |
| **singleton** | One-instance ECS component, e.g. `AppDesc`, `ConfFile`, `TimeComponent`. |
| **Ref<T>** | `nc::Ref<T>` — intrusive ref-counted handle for `RefCounted`/`IResource` objects. The one handle type stored in components and persisted by archives. |
| **RID** | 64-bit opaque GPU/backend handle (`nc::RID`). Never persisted, never serialized. |
| **RTTI / TypeDB** | The reflection layer: `NSTRUCT_V` / `NCLASS` / `NC_COMPONENT(_API)` + `NC_PROPERTY` fields. Headers look up; generated TUs construct `RecordInfo` / `ObjectClass` at CRT; `TypeDB::get()->initialize()` seeds the cache. Drives the inspector, archives, and `Material` params. |
| **ServiceDB** | Service locator: `context.services.provide<T>()` / `resolve<T>()`. Services implement `IService`. |
| **AppContext** | `nc::AppContext` — `AppDesc`, `ConfFile` config, and `ServiceDB` (including the `ResourceLoader` / `ResourceSaver` services). Reachable from a `Scene` via `get_app_ctx()`. |

## Resources & rendering **(engine)**

| Term | Meaning |
|---|---|
| **IResource** | Base of `Mesh`, `Image` (CPU-only), `Texture2d`, `EnvironmentMap`, `Material`, `Shader`/`MaterialShader`, `AudioClip`, `Font`. Owns CPU data **and** drives its live representation via `install(AppContext&)` / `release()`. |
| **Texture2d** | 2D RGBA8 sRGB texture deriving from `Image`; adds `mip_count` and a packed mip chain in the inherited `pixels` blob. `Texture2dCompiler` generates the chain at compile time (linear-light box filter); `install()` uploads base + mips via `Texture2DDesc`. `Image` itself never uploads. |
| **install()** | Idempotent, main-thread materialization of a resource's backend representation; returns its `RID` (or invalid). `ResourceLoader` calls it after load/reload; consumers still pull it for in-memory resources, device resets, and dependency changes. `get_revision()` bumps on rebuild. |
| **ResourceLoader** | `IService` registered at startup with an injected `AppContext*`. Owns records (`path → header/state/handle`), the RID cache, and reverse handles. `load(path, LoadMode, type)` / `load<T>(path)`, `find(path)`, `find_handle(resource)`, `get(rid)`, `unload_resource`, `unload_all`. Load modes: `CACHED` (reuse), `REPLACE` (new slot, old RID retired), `REFRESH` (in place via `refresh_from()` + `mark_reloaded()`, re-runs `install()`, emits `ReloadEvent`, keeps `READY` on failure). Resolves install dependencies and runs `install()` before `READY`; reads loose files through `FileSystem`. |
| **FileSystem** | Process-global PhysicsFS wrapper (`ncore/filesystem/`). `Application::init()` mounts `./data` at `data/` and the user dir (`AppDesc.user_dir` or `SDL_GetPrefPath`) at `user/`; only `user/` is writable. Loose-only: no packs/manifests yet. Read-only; not a resource type. |
| **IResourceFormatLoader / Saver** | Format plugins. The binary container loader/saver handle every compiled format and resolve the concrete class through `ResourceFactory`. |
| **ResourceSaver** | `IService` registered at startup; `save(resource, path, meta)` is non-static and dispatches to the saver for a resource's format id. `ResourceFormatSaverBinary::serialize_resource()` builds `NCRS` bytes publicly; its `save()` writes through `FileSystem` (`user/` only). Offline tools write physical files through `IResourceCompiler::save_resource()` (`serialize_resource()` + `std::ofstream`). |
| **ResourceHeader / NCRS** | Per-artifact metadata and container: `"NCRS"` magic, container version (`CURRENT_VERSION = 1`), type/format id, resource version, combined source hash, install dependencies, payload-to-end-of-stream. No payload-size field and no v1 read fallback. |
| **descriptor** | Backend-neutral POD input to `RenderDevice` (`MeshUploadDesc`, `Texture2DDesc`, `TextureCubeDesc`, `MaterialCreateDesc`, `ShaderProgramDesc`, `AudioStreamDesc`). Resources build these; the renderer never sees resource types. |
| **import descriptor / sidecar** | Required tools-only `<source>.descriptor` SJSON file next to each compilable source (e.g. `water.slang.descriptor`, `water.png.descriptor`). Holds `type`, optional `version`, `compile_dependencies`, `install_dependencies`, and `options`/extra import settings; parsed into `ResourceCompileDescriptor`. Never shipped or read by the runtime. Not a render descriptor. |
| **RenderDevice / Compositor** | `RenderDevice` (ncore `IService`) owns GPU resource pools, the PSO cache, neutral descriptor uploads, and `compute_pass(ComputePassDesc)`; knows nothing about resources. `Compositor` (seaengine app-level) owns swapchains and composes the renderers: spatial -> post -> tonemap/canvas -> present. |
| **GpuRenderTarget** | App-level render-target helper owned by each renderer (`SpatialRenderer`, `PostProcessRenderer`); creates/resizes color/depth textures directly through `RenderDevice`/`GfxInterface`. |
| **post pipeline** | Frame chain: spatial geometry (including the transparent water surface) -> `SpatialRenderer` linear `RGBA16F` scene target (+ `D32_FLOAT` depth) -> `PostProcessRenderer` full-res compute height fog (`post/fog`, skipped on sky via cleared depth) -> compute bloom passes (prefilter + blur) -> graphics tonemap + canvas/UI into `RGBA8_UNORM_SRGB`/swapchain -> present. Spatial materials declare `[ColorFormat(3)]`, tonemap `[ColorFormat(2)]`. |
| **aerial height fog** | Exponential height fog in `post/fog.slang` applied to all spatial geometry before bloom/tonemap; density/falloff/ambient live under `Post` in `settings.cfg` (legacy `Water.fog_*` fallback). Horizon color comes from SH sky irradiance; the skybox and water reflection horizon blend (`fog_sky_height`) keep direction-based horizon haze. |
| **SPATIAL / CANVAS** | `RenderType` — world-space geometry vs screen-space UI geometry. |
| **device revision** | Counter bumped on renderer shutdown/API change; resources compare it to avoid releasing RIDs after the service is gone. |
| **layering rule** | `ncore/services/**` may include the top-level foundation headers, `structs/**`, `types/**`, `utils/**` and other `services/**` - **never** `runtime/**`. No exceptions: offline resource compilers live under `ncore/tools/`, not `ncore/services/`. |

## Resource toolchain **(tools)**

| Term | Meaning |
|---|---|
| **ResourceCompileContext** | Per-compile context: path normalization, required descriptor load, recursive dependency/hash tree, combined hash, and physical output derivation (`<output_root>/<relative>.<format>`). |
| **ResourceCompileDescriptor** | Parser/validator for `<source>.descriptor` SJSON (`type` required; missing/invalid/unregistered fails; missing `type` asserts). |
| **IResourceCompiler / ResourceCompilerRegistry** | Compiler interface (`perform_up_to_date_check`, `compile`, `save_resource`, `get_additional_dependencies`) and type-name registry. Implementations: `StbImageCompiler`, `Texture2dCompiler`, `EnvironmentMapCompiler`, `ShaderCompiler`, `MaterialShaderCompiler`, `TrueTypeFontCompiler`. |
| **ResourceCompileDatabase** | SQLite cache: `compiled_resource(resource, output, source_hash)`, `compile_dependency(resource, path)`, `meta(key, value)`. Validates `schema_version` and `compiler_fingerprint` (clears records on change). |
| **combined hash** | `ResourceCompileInfo::calculate_combined_hash()`: node-kind marker, `compiler_version`, descriptor version, raw descriptor bytes, source hash, and dependency hashes. `ResourceCompileContext::get_resource_hash()` returns it. |
| **raw dependency** | Sidecar-less include-only file (e.g. `water_common.slang`) hashed directly as a dependency node with marker `0`; no artifact produced, used only by roots that include it. |
| **NCA1 / NCD1** | Framed binary stdio protocols: `NCA1` (`worker_protocol.h`) between `ncore-resourced` and `ncore-resourcec --worker`; `NCD1` (`server_protocol.h`, header-only) between the editor and `ncore-resourced --ipc`. Frame: magic + u32 payload size + payload. |
| **ResourcePipeline** | Editor-side client (`seaengine/src/editor/io/resource_pipeline.*`) owning an out-of-process `ncore-resourced --ipc` child; sends `COMPILE_ALL`, consumes `SOURCES`/`COMPILE_STARTED`/`COMPILE_FINISHED`, and calls `ResourceLoader::load(path, LoadMode::REFRESH)` for already-cached outputs. Does not link `ncore-tools`. |

## Ocean / world **(app)**

| Term | Meaning |
|---|---|
| **Explore Mode** | The default experience: immersive free-cam sandbox, no authoring UI. Selected by the absence of `--editor` **in non-Debug builds only** (Debug forces editor — see AGENTS.md). |
| **Editor mode** | Authoring UI inside the same binary: `--editor`, boots `sea::editor::bootstrap_editor()`. |
| **MainScene** | `sea::MainScene` — the app's `Scene`: fly camera, skybox, water, editor bootstrap. |
| **PlayerFlyCam** | Free-cam component + `Flycam_Mover` system (6DOF, wheel-speed). |
| **water clipmap** | Camera-centred, multi-level LOD grid for the ocean surface (`create_water_clipmap`). Level 0 quad = `base_spacing`; horizon/extent come from `Water` config. The mesh follows the camera on the XZ plane and is Y-locked. |
| **level** | One clipmap LOD ring. Each level doubles spacing; `chunk_cells` splits a level into vertex-generation blocks. |
| **chunk** | Vertex-generation block inside a clipmap level. It does not currently create a separate draw/cull layer. |
| **morph transition** | Vertex-blend zone where one clipmap level fades into the next (`morph_transition_width`), hiding LOD seams. |
| **horizon fade** | The hazy horizon blend where the distant water and sky converge; produced by the post fog pass on the water plus the matched skybox horizon haze and water reflection blend. |
| **wave cascade** | One JONSWAP spectrum + FFT resolution band (`Water.Cascade*` blocks in `settings.cfg`). 4 cascades by default. |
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
