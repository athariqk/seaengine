# Architecture

Module map for SeaEngine. This file describes **structure and data flow**; build/run commands and
coding conventions live in `AGENTS.md`, vocabulary in `GLOSSARY.md`, and decisions in `docs/adr/`.

Last reviewed: 2026-12-27.

## Reading order

1. `ncore/include/ncore/application.h` — app lifecycle and `AppDesc`.
2. `ncore/include/ncore/app_context.h` — `AppContext` and the `ServiceDB`.
3. `ncore/include/ncore/filesystem/filesystem.h` + `path.h` — loose `data/`/`user/` virtual filesystem.
4. `ncore/include/ncore/runtime/scene.h` — `Scene`: default `IGameWorld`, plugin registration.
5. `ncore/include/ncore/runtime/node.h` — `Node`: thin wrapper over an ECS entity.
6. `ncore/include/ncore/runtime/ecs/ecs_world.h` + `ecs_system.h` + `ecs_query.h` — ECS surface.
7. `ncore/include/ncore/runtime/components.h` — engine components (`Transform3DComponent`, …).
8. `ncore/include/ncore/types/types.h` — RTTI (`NSTRUCT_V`, `NCLASS`, `NC_COMPONENT`, `NC_PROPERTY`).
9. `ncore/include/ncore/runtime/resources/*.h` — resource classes (`IResource::prepare`).
10. `ncore/include/ncore/services/{resource_loader,resource_saver,render_device}.h` +
    `ncore/include/ncore/io/{resource_format_binary,resource_header}.h`
    - loading, saving, `NCRS` container, record states and events; `RenderDevice` owns the GPU backend.
11. `ncore/include/ncore/services/servicedb.h`, `ncore/include/ncore/graphics/renderer.h`,
    `seaengine/src/renderer/{compositor,spatial_renderer,canvas_renderer}.h` - service registry,
    neutral descriptors, and the app-level render orchestration built on `RenderDevice`.
12. `seaengine/src/main.cpp` - entry point, `--editor` flag, Debug override, config path.
13. `seaengine/src/main_scene.cpp` - how the app scene is assembled (camera, skybox, water, editor).
14. `seaengine/src/water/` — the ocean-specific subsystem.
15. `seaengine/src/editor/editor_bootstrap.h` + `editor.h` — editor entry points.
16. `ncore/tools/common/include/ncore_tools/resources/{compiler_context,compiler,compile_descriptor,compile_database}.h`
    — offline resource compile pipeline.
17. `ncore/tools/resource_compiler/main.cpp` + `ncore/tools/resource_server/src/main.cpp` —
    `ncore-resourcec` and `ncore-resourced`.
18. `seaengine/src/editor/io/resource_pipeline.*` — editor hot-reload client.

## Module tree

```
ncore/                              Engine library (nc::), shared: ncore.dll / ncore_d.dll
  include/ncore/
    ncore.hpp                      Umbrella header (all public includes)
    collection.h, string.h, errors.h, memory.h, random.h, typedefs.h,
    version.h, alloc_overrides.h  Foundation layer (top-level headers)
    application.h                  Application, AppDesc, AppVersion, lifecycle
    game_world.h                   IGameWorld
    app_context.h                  AppContext: AppDesc + ConfigFile + ServiceDB
    filesystem/                    filesystem.h (PhysicsFS wrapper), file.h, path.h
    audio/                         audio_desc.h
    events/                        event_base.h, events.h
    graphics/                      gfx_types.h, gfx_interface.h, renderer.h, render_stats.h,
                                   material/mesh/shader_program/texture_desc.h,
                                   render_type.h, vertex_format.h
    io/                            input_event.h, resource.h, resource_factory.h,
                                   resource_format_binary.h, resource_header.h,
                                   binary/text serialization, serialization_common
    os/                            window_event.h, window_types.h
    structs/                       Vec2/3/4, Mat4, Quaternion, Color, Rect, RID, AABB
    types/                         types.h (RTTI macros), typeinfo, typedb, variant
    object/                        reference.h (Ref<T>), object.h, object_info
    runtime/
      scene.h, node.h, components.h
      ecs/                         ecs_world, ecs_system, ecs_query, ecs_entity,
                                   ecs_component, ecs_events
      resources/                   audio_clip, environment_map, font, image, material, mesh, shader
    services/                      service.h, servicedb.h, audio_service.h, event_bus.h,
                                   input_service.h, operating_system_service.h, render_device.h,
                                   resource_loader.h, resource_saver.h
    shaders/ structs/ types/ utils/
  src/                             Implementations + backends
    application.cpp, memory.cpp, asan_leaks.cpp
    backends/{diligent,flecs,nflibs,physfs,sdl}/
    filesystem/ graphics/ io/ object/ os/ runtime/ services/ shaders/ structs/ types/ utils/
  external/                        Vendored: Diligent, flecs, nflibs, PhysicsFS, SDL3, …
  tools/                           Toolchain targets (see below)
  tests/                           Engine tests (EXCLUDE_FROM_ALL)
  misc/                            Version template + reflected headers

ncore/tools/                       Toolchain (ncore-tools + CLI executables)
  common/                          Shared library `ncore-tools` (nc::tools)
    include/ncore_tools/
      filesystem/path.h, hashing/hash.h, resources/…, export.h
      resources/                   compiler, compiler_context, compiler_registry, compile_descriptor,
                                   compile_database, worker_protocol, server_protocol (header-only),
                                   compilers/{stb_image, environment_map, shader, material_shader,
                                   truetype_font, slang_compiler_base, stb_image_load}
    src/                           filesystem/watcher, hashing/hash, resources/… (+ compilers/)
    external/                      Vendored: sqlite3, stb, libzip; subprocess header
  resource_compiler/               ncore-resourcec: single-file CLI + `--worker` process
  resource_server/                 ncore-resourced: watcher daemon + `--ipc` editor protocol

seaengine/                         Application (sea::), executable target `SeaEngine`
  misc/settings.cfg                Reference config template (SJSON: WindowSettings, RenderSettings,
                                   Water, Water.Cascade0.., Log, Assets); not copied automatically
  misc/resbuild.py                 Embeds splash0.bmp into the executable
  src/
    main.cpp                       Entry point; SeaEngineApp wires MainScene
    main_scene.h/.cpp              Flycam system, camera, skybox, water, editor bootstrap
    components.h                   App-local components (ScreenFadeComponent,
                                   PlayerFlyCamComponent)
    renderer/                      Compositor + canvas_renderer + spatial_renderer
                                   (borrows ncore RenderDevice / GfxInterface)
    video_plugin.h/.cpp            SeaEngine video/window/render ECS plugin (RenderState)
    water/                         water_sim, water_mesh (clipmap), wave_generator,
                                   wave_cascade_params (WaterSimComponent)
    tests/                         test_compute_shader
    editor/                        Editor module (always compiled, active only in editor mode)
      editor.h/.cpp                Editor shell (panels, dockspace, selection)
      editor_factory, editor_selection, editor_components
      editor_bootstrap.h/.cpp      bootstrap_editor / shutdown_editor
      panels/                      toolbar, scene tree, inspector, assets, console, performance
      inspector/                   property grid, drawers, widgets, plugins
      io/                          resource_pipeline: out-of-process `ncore-resourced --ipc` client
      plugins/                     gui_plugin (ImGui service wiring)
      fs/                          path utilities
      backends/imgui/              style + utils
  external/                        Vendored: ImGui, ImGuizmo, FreeType
  data/                            Raw sources + required `<source>.descriptor` sidecars
                                   (shaders/, images/, fonts/)

tools/
  reflector/                       ncore-reflector: RTTI codegen (runs at build time; *.gen.h)

scripts/                           Build helpers invoked from CMake/PowerShell
                                   (generate_reflection.py, resbuild.py, buildlog.py,
                                   functions.cmake, tidy.ps1, format.ps1)

legacy/                            Archived prototypes (eons-game, premake). NOT built.
.scratch/                          Specs + issue tickets (see docs/agents/issue-tracker.md)
docs/                              Vision, architecture, ADRs, agent docs
```

## Dependency rules

| Rule | Why |
|---|---|
| `ncore` never includes or links `seaengine` or `ncore-tools` | Engine stays reusable; tooling depends on the engine, not the reverse. |
| `ncore/services/**` never includes `ncore/runtime/**` | Layering: runtime depends on services, not the reverse. |
| `runtime/**` may include `services/**`, `graphics/**`, `io/**`, `types/**`, `structs/**`, `utils/**` | Resources need service descriptors to `prepare()`. |
| `seaengine/src/renderer/**` owns `Compositor`; ncore never includes `seaengine` | `Compositor` borrows ncore `RenderDevice`; `RenderDevice` owns the Diligent backend and GPU-bound resource caches. |
| `seaengine/src/video_plugin.*` owns `register_video_plugin` and `RenderState` | ncore `Scene::on_ready` only runs ncore plugins. |
| `ncore-tools` may include `ncore/**`; tools sources live under `ncore/tools/` | Offline compile pipeline lives outside the runtime library. |
| `SeaEngine` links `ncore` only; it may include header-only `ncore_tools/resources/server_protocol.h` | The editor must not link `ncore-tools` (Slang/stb/FreeType/SQLite stack). |
| App/editor code includes `ncore/...` only | No reaching into `ncore/src/`. |
| `ncore/external/**`, `seaengine/external/**`, `ncore/tools/common/external/**` are read-only | Vendored trees. |

Audit (should print nothing):

```powershell
Select-String -Path ncore/include/ncore/services/**/*.h -Pattern "ncore/runtime"
```

             on_register()                     GameApplication provides OperatingSystemService, EventBus,
                                               RenderDevice, InputService, AudioService,
                                               ResourceLoader, ResourceSaver
             services.init(...)                each IService::init(ConfigFile) in registration order
             on_init()                         GameApplication creates world via create_world()
                 MainScene::on_ready()         Scene::on_ready() registers ncore plugins, then app content
                     register_core_plugin()    GlobalState, time, FPS, ECS plumbing
                     register_inputs_plugin()  input actions + mouse-capture component
                     register_audio_plugin()   audio playback ECS plugin
                     register_debug_plugin()
                     bootstrap_default_systems()
                     ensure_root_node_exists()
                     finalize_ordering()       deterministic system order within phases
                     sea::register_video_plugin() adds RenderState/Compositor, syncs mesh/material/renderable
                     finalize_ordering()       re-finalize after app plugin systems were added
                     MainScene builds camera/skybox/water/editor
   loop: Application::run()
     ├─ fixed updates at 60 Hz
     └─ variable update → Scene::on_variable_update(dt)
         ├─ process_pending_tasks()
         ├─ process_pending_node_deletions()
         └─ ecs_world.progress(dt) → phases → render submission
   finish: GameApplication::on_finish() → scene.on_exit(); services clear;
           FileSystem/TypeDB/logger shutdown
```

Notes:

- `AppDesc.config_file` is `user/settings.cfg` in `seaengine/src/main.cpp`. The reference template
  is `seaengine/misc/settings.cfg`; the runtime does not auto-copy it, and a missing file logs a
  warning and falls back to defaults. Only `user/` is writable.
- Structural ECS changes during iteration are forbidden. Use `Scene::queue_destroy_node()` and the
  task queue; the engine drains them in `PRE_FRAME`/`Scene::on_variable_update`.
- Editor mode is decided in `seaengine/src/main.cpp` (command line; forced on in Debug builds) and
  consumed by `MainScene::on_ready()` → `sea::editor::bootstrap_editor(*this)`.

## Resource → renderer pipeline

```
ResourceLoader::load<T>(path)          IService; resolves through FileSystem (loose data/)
  → resolve_path()                     appends `.<format-id>` unless an exact artifact exists
  → ResourceFormatLoaderBinary         parses NCRS header, ResourceFactory creates concrete class
  → IResource (CPU data + Ref<T> deps)
  → install dependencies              resolved and marked READY before on_loaded()
  → on_loaded()                       derived CPU state (shader configs, material layout)
  → IResource::install(AppContext&)    build neutral descriptor, call RenderDevice
      Mesh             → MeshUploadDesc
      Image            → CPU-only (no GPU upload; base pixels for Texture2d)
      Texture2d        → Texture2DDesc (base level + packed mip chain)
      EnvironmentMap   → TextureCubeDesc (radiance + prefiltered specular cubes) + SH9
      Shader           → shader_program_create(ShaderProgramDesc)
      Material         → material_create(MaterialCreateDesc) + set_param/texture
      AudioClip/Font   → no installed representation
  → READY                              RID stored on the resource, consumed by components/systems
```

- Reads/writes go through `FileSystem` (`ncore/filesystem`), a process-global PhysicsFS wrapper.
  `Application::init()` mounts the current working directory's `./data` at `data/` and the user
  directory (`AppDesc.user_dir` or `SDL_GetPrefPath`) at `user/`. Both are readable; only `user/`
  is writable. The runtime is **loose-only**: there is no pack/manifest layer yet
  (`PackManifest`, `VirtualFileSystem`, and `prefer_loose` no longer exist).
- Compiled artifacts live under `data/` with the source filename preserved and the compiled format
  appended: `shaders/water/fft_compute.slang.nshd`, `shaders/water/water.slang.nmts`,
  `shaders/post/bloom_prefilter.slang.nshd`, `shaders/ui/editor_canvas.slang.nmts`,
  `images/sea_foam.png.ntex` (mip-mapped texture),
  `images/water.png.nimg` (CPU-only image), `images/kloppenheim_01_puresky_4k.hdr.ncem`,
  `fonts/SpaceGrotesk-SemiBold.ttf.nfnt`.
  `fs::Path` lowercases paths. There is no sub-resource `_` flattening path in the current runtime.
- `ResourceLoader::resolve_path()` accepts the source path used at call sites (e.g.
  `data/shaders/water/water.slang`): it tries the exact path first if it already carries a
  registered format extension and exists, otherwise appends `.<format-id>`. A typed load only tries
  its own format; an untyped load tries every registered format; if none exist, the original path is
  preserved for raw loaders.
- Artifacts use the `NCRS` container (`resource_format_binary.*`; header in `resource_header.h`):
  `"NCRS"` magic, container version (`ResourceHeader::CURRENT_VERSION == 1`), resource type/format
  id, resource version, combined dependency-chain source hash, install-dependency count, install
  dependency paths (`u16 len + UTF-8 bytes` each), then the payload to end-of-stream. There is no
  payload-size field and no legacy read path; change the format and rebuild artifacts.
- `ResourceLoader` owns records (`path → header/state/handle`), the `RIDPool` cache, and reverse
  handles. `ResourceState` is `UNLOADED → QUEUED → LOADING → WAITING_INSTALL → READY`, or `FAILED`.
  A record reaches `READY` only after every install dependency is `READY` and its own
  `IResource::install()` has been attempted. `LoadMode::CACHED` returns an existing handle,
  `REPLACE` retires the old slot and loads a new object, and `REFRESH` reloads in place via
  `IResource::refresh_from()` + `mark_reloaded()` and re-runs `install()`. `REFRESH` keeps the
  record `READY` if the read fails. Loads emit `LoadEvent` and in-place refreshes emit `ReloadEvent`.
- `IResource::install(AppContext&)` builds a neutral descriptor (`MeshUploadDesc`, …) and calls
  `RenderDevice`; the renderer never sees resource types. `ResourceLoader` injects the
  `AppContext` and runs `install()` as the final load/reload stage (best effort — non-GPU resources
  may have no installed representation, and the renderer may not be ready yet).
- `install()` is **idempotent and main-thread only**. Consumers still call it for in-memory
  resources, device-reset recovery, and dependency/revision propagation (e.g. material pulls its
  shader, scene plugins re-check meshes/materials per frame).
- `get_revision()` bumps on rebuild; consumers compare revisions to detect a new installed
  representation.
- The renderer never sees resource types — only descriptors and RIDs. Keep it that way.
- `register_video_plugin()` is a pure consumer: it installs/pulls component resources and hands RIDs
  to the spatial renderer through the compositor.
- Renderers own their offscreen render targets through `GpuRenderTarget` (which creates/resizes
  textures directly through `RenderDevice`/`GfxInterface`). `SpatialRenderer` owns the linear
  `RGBA16F` + `D32_FLOAT` scene target; `PostProcessRenderer` owns the full-resolution HDR fog
  target, the half-resolution HDR bloom targets (`UNORDERED_ACCESS | SHADER_RESOURCE`), the fog
  constant buffer, and the linear clamp sampler. `Compositor` owns only swapchains and composes:
  spatial -> post fog -> post bloom -> tonemap/canvas -> present.
- `RenderDevice::compute_pass(ComputePassDesc)` dispatches compute work with SRV/UAV resources,
  push constants, optional globals (`g_Scene`/`g_LightEnv`), and a dispatch grid; pipeline and
  uniform set are cached per shader. Post compute passes bind `PostProcessRenderer`'s linear
  clamp sampler (not the engine default WRAP sampler) so edge sampling never wrap-bleeds. Post
  compute shaders are plain `Shader` resources (`post/fog`, `post/bloom_prefilter`,
  `post/bloom_blur` -> `.nshd`). The full-resolution fog pass reads the spatial color + depth,
  reconstructs linear view depth from the projection terms, and applies exponential height fog
  with SH horizon color from `g_FogParams` before bloom/tonemap. Sky pixels are excluded by
  cleared depth (`depth >= 1`): the skybox is drawn with `DepthWrite(0)` and keeps its own
  direction-based horizon haze. Bloom prefilter reads the fogged color and downsamples to
  half-res; blur keeps its 9-tap Gaussian at one-texel spacing and widens the glow by running
  several H/V iterations (`bloom_radius`), avoiding the ghost-tap lattice produced by scaling
  tap offsets. The water surface is not part of post: it is drawn by `SpatialRenderer`'s
  transparent pass (see Ocean subsystem). The clipmap also inserts half-spacing center levels via
  `Water.center_refinement` for a finer near-camera waterline mesh.
- Tonemap remains a canvas `MaterialShader` (`[ColorFormat(2)]`, writing
  `RGBA8_UNORM_SRGB`/swapchain); spatial materials (`skybox`, `water`, `blinn_phong`) declare
  `[ColorFormat(3)]` (`RGBA16F`). The Slang compiler reflects `[ColorFormat(n)]` into
  `MaterialShader::color_format` -> `MaterialStateDesc::color_format` -> PSO render-target format.
- Post tuning lives under the `Post` block in `settings.cfg` (bloom threshold/knee/radius/intensity,
  exposure, fog enable/density/falloff/ambient). Fog values fall back to the legacy
  `Water.fog_density`/`Water.fog_falloff`/`Water.fog_ambient` keys when absent. `MainScene` also
  creates a `PostProcess` scene node with a reflected `PostProcessComponent`, so the values are
  live-editable through the normal Inspector panel.
- `ResourceSaver` is an `IService` registered at startup; `save(resource, path, meta)` is non-static
  and dispatches to the saver for the resource's format id. `ResourceFormatSaverBinary` exposes
  `serialize_resource(resource, meta, Blob&)` to build `NCRS` bytes in memory; its `save()` writes
  through PhysicsFS (`user/` only). Offline compilation writes physical output files itself via
  `IResourceCompiler::save_resource()`, using `serialize_resource()` + `std::ofstream`; there is no
  `save_physical` method.

### Texture colour space

Uploaded `Texture2d` textures are **sRGB-encoded LDR RGBA8**: `Texture2d::install()` uses
`RGBA8_UNORM_SRGB`, so the GPU decodes samples to linear when a shader reads them and the
`RGBA8_UNORM_SRGB` camera target encodes them again on write. That round trip is the identity,
which means the *source* must already be sRGB-encoded. `Image` is the CPU-only RGBA8 pixel
container (`pixels` blob) shared as `Texture2d`'s base class; it does not upload to the GPU.

`ncore-resourcec` enforces sRGB storage at import: `load_image_rgba8_srgb()`
(`ncore/tools/common/src/resources/compilers/stb_image_load.*`) decodes 16-bit sources at full
precision, reads PNG `sRGB`/`gAMA`/`iCCP` metadata, and applies linear→sRGB for linear-light sources
before storing pixel bytes. Poly Haven's 16-bit PNGs carry a "Linear sRGB" ICC profile with a
gamma-1.0 TRC; uploading those samples as sRGB makes a correct sky render 2–3× too dark. Import
options in `<source>.descriptor` (`flip_y`, `color_space = "AUTO" | "SRGB" | "LINEAR"`) can
override this. `StbImageCompiler` emits single-level `Image` (`nimg`);
`Texture2dCompiler` emits `Texture2d` (`ntex`) and, by default, generates the full mip chain down
to 1×1 during compilation with `generate_mip_chain_rgba8_srgb()` (RGB averaged in linear light:
sRGB decode → box filter → sRGB encode; alpha averaged linearly). The packed chain is stored in the
inherited `pixels` blob with `mip_count` and uploaded as one immutable texture. Descriptor
`mipmaps = false` opts out to a single level. Anything constructing a `Texture2d` outside the
compilers must encode to sRGB and pack its levels itself.

`EnvironmentMap` is the linear HDR exception. `EnvironmentMapCompiler` decodes its equirect
source to linear RGBA32F with `load_image_rgba_linear_f32()` (`.hdr` through `stbi_loadf`, every
other image through the sRGB RGBA8 path converted to linear) and bakes:
- an `RGBA16F` radiance cube (`face_size`, default 512);
- a GGX-prefiltered `RGBA16F` specular cube (`prefilter_face_size`, default 128) with one mip per
  roughness step;
- 9 real SH irradiance/pi coefficients (`sky_sh`).
The runtime uploads both cubes as immutable mip-mapped `TextureCubeDesc`s; shaders sample them in
linear HDR, apply `sky_exposure` and `aces_tonemap()` (`environment_common.slang`), and rely on the
sRGB target for the final encode. Radiance/prefilter faces are packed face-major (+X, -X, +Y, -Y,
+Z, -Z), mip-ascending per face, with explicit row pitches.

## Offline resource toolchain

The toolchain is separate from the runtime library:

```
ncore-tools (shared library, ncore/tools/common)
  ResourceCompileContext        path normalization, required descriptor load, dependency tree,
                                combined hashing, output derivation
  ResourceCompileDescriptor     `<source>.descriptor` SJSON parser/validator
  IResourceCompiler             up-to-date check, compile wrapper, save_resource()
  ResourceCompilerRegistry      resource type name -> compiler lookup
  ResourceCompileDatabase       SQLite cache: compiled_resource, compile_dependency, meta
  compilers/                    StbImageCompiler (Image), Texture2dCompiler (Texture2d),
                                EnvironmentMapCompiler (EnvironmentMap), ShaderCompiler (Shader),
                                MaterialShaderCompiler (MaterialShader), TrueTypeFontCompiler (Font)
  hashing/hash.*                Fnv1a64 RAII/OOP content hasher
  filesystem/path.*, watcher.*  platform path helpers, filesystem watcher
  worker_protocol.*             NCA1 frames (server <-> compiler worker)
  server_protocol.h             NCD1 frames (header-only; editor <-> server)

ncore-resourcec                 single-file compile CLI + persistent `--worker` process
ncore-resourced                 headless watcher daemon driving workers; `--ipc` serves editor
```

`bundler.h/.cpp` remain in the tree untouched but are **excluded from the library build**; pack
generation is deferred and the runtime is loose-only.

### Descriptor sidecars

Every compilable source requires a sibling `<source>.descriptor`. There is no fallback or type
inference: a missing sidecar, missing `type`, invalid field, or unregistered type fails compilation
(a missing type trips `NC_ASSERT_MSG` in the context builder). The sidecar is tools-only SJSON
parsed by `parse_var()` into `ResourceCompileDescriptor`; it is never shipped or read by the runtime.

```sjson
type = "MaterialShader"                    // required; matches IResourceCompiler::get_resource_name()
version = 1                                // optional positive u32; participates in the hash
compile_dependencies = ["shaders/x.slang"] // optional extra authored inputs (source-root relative)
install_dependencies = ["data/..."]        // optional data/ fs::Path entries copied into NCRS header
options = { flip_y = false }               // optional object; compiler-specific import settings
// Extra top-level members are also merged into options (explicit `options` wins on collision).
```

All current sources in `seaengine/data` under `shaders/`, `images/`, and `fonts/` have sidecars
(e.g. `type = "Shader"`, `"MaterialShader"`, `"Image"`, `"Texture2d"`, `"EnvironmentMap"`, `"Font"`).
`shaders/water/water_common.slang` is include-only and intentionally has no sidecar; it is never a
compile root.

### Dependencies and hashing

`ResourceCompileContext` builds a recursive dependency tree from descriptor `compile_dependencies`
plus compiler-reported `get_additional_dependencies()` (Slang `#include` scanning). Dependencies are
normalized, deduplicated, and checked for cycles. The combined hash
(`ResourceCompileInfo::calculate_combined_hash()`) includes a node-kind marker, compiler version,
descriptor version, `<source>.descriptor` bytes, source content hash, and every dependency hash.
A nested dependency without a sidecar (such as `water_common.slang`) is hashed directly as a raw
dependency node with marker `0` and produces no artifact; editing it invalidates exactly the roots
that include it.

`IResourceCompiler::perform_up_to_date_check()` skips compilation only when force is off, a DB is
open, the stored record hash/output match, and the physical output exists. `compile()` runs
`compile_impl()`, then stores a success record (with dependency edges) or a failure record
(`store_failure`, preserving existing edges when dependencies could not be resolved). Physical
output is written by `IResourceCompiler::save_resource()` (`ResourceFormatSaverBinary::serialize_resource()`
+ `std::ofstream`, creating parent directories).

The SQLite DB (`ncore/tools/common/external/sqlite3`) stores `compiled_resource(resource, output,
source_hash)`, `compile_dependency(resource, path)`, and `meta(key, value)`. Keys are lowercased
source-root-relative paths; outputs are output-root-relative. `store()` evicts any other record
claiming the same output. `ncore-resourcec` validates `schema_version` (`1`) and a
`compiler_fingerprint` (executable size + mtime by default on Windows) on open; changes clear
compiled records while keeping dependency edges.

### Tools and protocols

- **`ncore-resourcec`** — flags `--compile <source>`, `--root <source_root>`, `--outdir <output_root>`,
  `--source-root` / `--output-root` overrides, `--db <path>`, `--worker`,
  `--compiler-fingerprint`, `--force`, `--quiet`. Single compile prints `OK:` / `SKIP:` / `FAILED:`
  and sets the exit code. `--worker` requires `--db` and speaks `NCA1` frames on binary stdio:
  `HELLO`, `COMPILE` (`task_id`, `force`, `source`, `source_root`, `output_root`), `RESULT`
  (`task_id`, `result`, `skipped`, `diagnostics`), `QUIT`; logs stay on stderr.
- **`ncore-resourced`** — flags `--root` (default `../../../../seaengine/data`), `--outdir` (default
  `data`), `--compiler` (default `ncore-resourcec.exe`), `--db` (default
  `<outdir>/asset_cache.db`), `--workers` 1–16 (default 2), `--debounce` seconds (default 0.15),
  `--compile-all`, `--force`, `--ipc`, `--quiet`. It scans sources with a recognized extension
  **and** a `.descriptor` sidecar, ignores the output root, debounces/dedupes file and sidecar
  changes, and drives persistent `ncore-resourcec --worker --db <cache> --compiler-fingerprint <fp>`
  processes. A changed file queues itself plus every cached reverse dependency
  (`dependents_of`). If a top-level directory has no cached records yet, the first change scans it
  to build the dependency graph; later edits take the narrow reverse-edge path. Deleting/renaming a
  source removes its output and record and re-queues dependents. Crashed workers are restarted (up
  to 5 times) and their in-flight record is erased before reporting failure. `--compile-all` queues
  every sidecar-backed source; warm up-to-date sources are skipped.
- **`--ipc` server mode** — `ncore-resourced` switches stdio to binary, writes `HELLO` and an
  initial `SOURCES` frame in `on_init()`, and starts a stdin reader thread. Frames are
  `magic "NCD1" | u32 payload_size | payload` (`header-only server_protocol.h`, 16 MiB payload cap,
  incremental resyncing reader); payload starts with `u8 type` plus little-endian fields
  (`u32 len + UTF-8` strings). Server→client: `HELLO`, `SOURCES`, `COMPILE_STARTED`,
  `COMPILE_FINISHED` (key, success, skipped, output, diagnostics), `FATAL`. Client→server:
  `COMPILE`, `COMPILE_ALL`, `QUIT`. `ResourceServer::init()` also queues `SOURCES_CHANGED`, so two
  initial `SOURCES` frames are normal. Daemon logs remain on stderr; `update(0.0)` is used because
  the server keeps its own steady clock.

## Editor asset pipeline

`seaengine/src/editor/io/resource_pipeline.*` is owned by `Editor` and is a real IPC client, not a
facade. It does not link `ncore-tools`; it includes only the header-only `server_protocol.h`.

Configuration comes from the `Assets` block in `settings.cfg` (read via `get_app_ctx()->config`):

- `enabled` (bool, default false) — spawn `ncore-resourced --ipc` on startup;
- `source_root` (default `../../../../seaengine/data`) — resolves against CWD, then executable dir;
- `output_root` (default `data`) — must match the data root `ResourceLoader` mounts;
- `compiler_path` (default `ncore-resourcec.exe`);
- `db_path` (optional; server defaults to `<output_root>/asset_cache.db`);
- `workers` (clamped 1–16, default 2), `debounce_seconds` (default 0.15).

Flow each editor frame:

1. Drain child stdout into `ServerFrameReader` and handle frames; drain stderr into a 4 KiB tail
   so the child never blocks on logs.
2. Once `HELLO` and the first `SOURCES` frame have arrived, send `COMPILE_ALL { force = false }` once
   and mark keys pending.
3. `COMPILE_STARTED` moves a key to in-flight; `COMPILE_FINISHED` clears both and records the
   output-entry. A successful **non-skipped** compile hot-reloads it only if it is already cached:
   `ResourceLoader::find(fs::Path("data/" + output))` is valid, then
   `load(path, LoadMode::REFRESH)` refreshes the live object in place. Skipped (up-to-date) results
   do not reload.
4. Failures set `last_ok = false` with diagnostics; `FATAL` sets the fatal flag. Unexpected child
   exit clears state, disables the pipeline, and reports exit code + last non-empty stderr line.
5. `set_enabled(false)`/`stop()` sends `QUIT`, polls briefly while draining pipes, then terminates
   the child if it does not exit. `compile(key)` and `reload_all()` request forced rebuilds.

The Assets panel (`seaengine/src/editor/panels/assets_panel.*`) lists source keys grouped by
top-level directory, shows real source/output roots, watch toggle, recompile-all, per-key compile,
status, and compiled entry.

Known limits: only resources already cached in `ResourceLoader` are reloaded; derived resources are
not recursively rebuilt, and shaders are the fully supported hot-reload case. Asset compilation is not a CMake build target: run `ncore-resourced` /
`ncore-resourcec` manually or enable `Assets.enabled` in the editor config to produce loose
`data/` artifacts.

## Ocean subsystem (`seaengine/src/water/`)

```
Water + Water.Cascade* in settings.cfg
  → MainScene::create_water()          creates WaterSimComponent node + update system
  → WaveGenerator::init_gpu()          allocates spectrum/FFT textures + compute PSOs
  → WaveGenerator::update(dt)          per frame: JONSWAP spectrum → modulate → Stockham FFT
                                       → unpack → displacement + normal maps
  → water.slang material               binds displacementMap, normalMap, sea foam detail
                                       texture, envMap (skybox), waterColor/foam/roughness
  → create_water_clipmap(desc)         camera-centred LOD grid (base_spacing, cells, levels,
                                       chunk_cells, horizon); XZ-follow, Y-locked
  → Morph transition                   hides LOD seams and the far clip
```

The water surface is a spatial object and physically based material: dielectric Fresnel (IOR 1.333)
with a GGX sun glint through the `g_LightEnv` directional light, split-sum prefiltered HDR sky
reflections, SH sky irradiance, Beer-Lambert absorption/tinted crest translucency (directional
subsurface scattering), ambient body scattering, and FFT-driven foam. It is a premultiplied-alpha
transparent spatial material drawn by `SpatialRenderer` in its transparent pass over the opaque
scene: Fresnel reflection and scattering are premultiplied, while alpha is the surface transmittance,
so the hardware blends it with the scene color directly. Seen from below, the material evaluates
exact dielectric water-to-air Fresnel with total internal reflection (Snell's window): the air-side
background passes through inside the window while total internal reflection shows the underwater
body/scatter radiance outside it. The surface normal is flipped toward the viewer so both sides
shade correctly. The skybox renders `Water.deep_color` below the horizon as the deep-water
background seen through the surface. Transparent spatial draws run a depth-only prepass (vertex
shader only, color writes disabled, depth writes enabled) before their color pass with depth writes
off, so only the nearest transparent layer is shaded/blended per pixel (no double blending, less
fragment overdraw). Aerial height fog is not in the water material: the post fog pass applies it
uniformly to all spatial geometry, while the water keeps the horizon reflection blend
(`fog_sky_height`) that matches the skybox's horizon haze. Artistic water controls (`scatter_color`,
`water_color`, `foam_color`, `deep_color`, `sss_intensity`, `env_strength`, `roughness`,
`normal_strength`, `absorption`, `fog_sky_height`) live in the `Water` block; fog parameters live
under `Post`.

Constants live in `WaveGenerator` (`NUM_SPECTRA = 4`, `DEFAULT_MAP_SIZE = 256`,
`map_size` must match `MAX_MAP_SIZE` in the FFT shaders). Material parameters and the clipmap
description are config-driven; prefer adding a key over hard-coding.

Known limit (see `docs/adr/0001-world-precision.md`): the scene is float32 world space today while
`MainScene` sets a large far plane and the clipmap reaches ~450 km. Precision work is pending.

## Where to add things

| Task | Files |
|---|---|
| New engine source / public header | `ncore/src/CMakeLists.txt`, `ncore/include/CMakeLists.txt` |
| New ECS component | `ncore/include/ncore/runtime/components.h` (`NC_COMPONENT_API`) or app-local header (`NC_COMPONENT`) + unit in `TypeDB` via macros |
| New renderer capability | descriptor in `ncore/graphics/*`, then `RenderDevice` / `Compositor`; never expose resource types |
| New resource type | header under `runtime/resources/`, `prepare()`/`release()`, format id, `ncore.hpp`, `register_resource_types`, both CMake lists |
| New app system/content | `seaengine/src/**` + list it in `seaengine/CMakeLists.txt` (add headers too: reflection codegen globs `src/**/*.h`) |
| New editor panel | `seaengine/src/editor/panels/` + register in `editor.cpp` |
| New config knob | `seaengine/misc/settings.cfg` template + read via `get_app_ctx()->config` |
| New asset kind | compiler backend in `ncore/tools/common/src/resources/compilers/`, register in `ResourceCompilerRegistry` constructor (`compiler_registry.cpp`), add to `ncore/tools/common/src/CMakeLists.txt`, add `<source>.descriptor` sidecars; compiler handles extension via `ResourceCompilerRegistry::recognizes_extension` |
| New tool source/header | add to the matching `ncore/tools/**/CMakeLists.txt` (and `ncore/tools/common/include/CMakeLists.txt` for public headers) |
| New IPC message | `ncore/tools/common/include/ncore_tools/resources/server_protocol.h` + server event/command handling + `resource_pipeline.cpp` |