# Architecture

Module map for SeaEngine. This file describes **structure and data flow**; build/run commands and
coding conventions live in `AGENTS.md`, vocabulary in `GLOSSARY.md`, and decisions in `docs/adr/`.

Last reviewed: 2026-11-09.

## Reading order

1. `ncore/include/ncore/application.h` — app lifecycle and `AppDesc`.
2. `ncore/include/ncore/runtime/scene.h` — `Scene`: default `IGameWorld`, plugin registration.
3. `ncore/include/ncore/runtime/ecs/ecs_world.h` + `ecs_system.h` + `ecs_query.h` — ECS surface.
4. `ncore/include/ncore/runtime/resources/*.h` — the resource model (`IResource::prepare`).
5. `ncore/include/ncore/services/video/render_service.h` — neutral-descriptor renderer facade.
6. `seaengine/src/main_scene.cpp` — how an app scene is actually assembled.
7. `seaengine/src/water/` — the ocean-specific subsystem.

## Module tree

```
ncore/                              Engine library (nc::), shared: ncore.dll / ncore_d.dll
  include/ncore/
    ncore.hpp                      Umbrella header (all public includes)
    application.h                  Application, AppDesc, AppVersion, lifecycle
    game_world.h                   IGameWorld
    app_context.h                  AppContext: AppDesc + ConfFile + ServiceDB + ResourceLoader
    core/                          errors, random, memory, alloc_overrides
    structs/                       Vec2/3/4, Mat4, Quaternion, Color, Rect, RID, AABB
    types/                         types.h (RTTI macros), typeinfo, typedb, variant
    object/                        reference.h (Ref<T>), object.h, classinfo
    runtime/
      scene.h, node.h, components.h
      ecs/                         ecs_world, ecs_system, ecs_query, ecs_entity,
                                   ecs_component, ecs_events
      io/                          resource_loader, resource_archive
      resources/                   audio_clip, cubemap, font, image, material, mesh, shader
    services/
      service.h, servicedb.h
      audio/ events/ input/ io/ physics/ video/{renderer/, window/}
    utils/                         assert, log, config, …
  src/                             Implementations + backends
    application.cpp
    core/ object/ runtime/ services/ structs/ types/ utils/
    backends/{diligent,flecs,sdl,slang,stb,truetype}/
  external/                        Vendored: Diligent, flecs, SDL3, Slang, stb, freetype, …
  (no runtime asset tree; ncore has no data/ yet)

seaengine/                         Application (sea::), single target `seaengine`
  main.cpp                         Entry: parses --editor, creates SeaEngineApp/MainScene
  settings.cfg                    Unified config ([WindowSettings], [RenderSettings], [Water],
                                   [Water.Cascade0..], [Log], [Assets])
  src/
    main_scene.h/.cpp              Flycam system, camera, skybox, water, editor bootstrap
    components.h                   App-local components (PlayerFlyCamComponent)
    water/                         water_sim, water_mesh (clipmesh), wave_generator,
                                   wave_cascade_params (WaterSimComponent)
    editor/                        Editor module (always compiled, active only in editor mode)
      editor.h/.cpp                Editor shell (panels, dockspace, selection)
      editor_factory, editor_selection, editor_components
      editor_bootstrap.h/.cpp      bootstrap_editor / shutdown_editor
      panels/                      toolbar, scene tree, inspector, assets, console
      inspector/                   property grid, drawers, widgets, plugins
      io/                          editor_assets, asset_importer, thumbnail_cache, asset_paths
      plugins/                     gui_plugin (ImGui service wiring)
      fs/                          path utilities
      backends/imgui/              style + utils
  external/                        Vendored: ImGui, ImGuizmo, FreeType
  data/                            App raw sources (shaders/, images/, fonts/)

tools/
  cppreflector/                  RTTI codegen (runs at build time; generates *.gen.h)
  asset_compiler/                  Raw folder → .pak compiler (assetc, used by asset_pipeline)

scripts/                           Build helpers invoked from CMake (generate_reflection.py, compile_assets.py)

legacy/                            Archived prototypes (eons-game, premake). NOT built.
.scratch/                          Specs + issue tickets (see docs/agents/issue-tracker.md)
docs/                              Vision, architecture, ADRs, agent docs
```

## Dependency rules

| Rule | Why |
|---|---|
| `ncore` never includes or links `seaengine` | Engine stays reusable; `seaengine` is the only consumer. |
| `ncore/services/**` never includes `ncore/runtime/**` | Layering: runtime depends on services, not the reverse. Enforced by review + audit grep. Exception: offline asset compilers (`services/io/asset_compiler.h` documents it). |
| `runtime/**` may include `services/**`, `types/**`, `structs/**`, `core/**`, `utils/**` | Resources need service descriptors to `prepare()`. |
| App/editor code includes `ncore/...` only | No reaching into `ncore/src/`. |
| `ncore/external/**` and `seaengine/external/**` are read-only | Vendored trees. |

Audit (should print only `asset_compiler.h`):

```powershell
Select-String -Path ncore/include/ncore/services/**/*.h -Pattern "ncore/runtime"
```

## Startup and frame flow

```
main()                                    seaengine/main.cpp
 └─ Application::init()                   AppDesc (name, version, ini), services, window
     └─ Application::run()                create_world() → MainScene; Scene::on_enter()
         ├─ add singletons AppDesc + ConfFile
         ├─ register_core_plugin()        time, transform propagation, deferred destroys
         ├─ register_video_plugin()       syncs mesh/material/renderable components
         ├─ register_inputs_plugin()      input state → components
         ├─ register_debug_plugin()       debug overlays/console
         ├─ (register_gui_plugin is commented out in Scene; the editor brings its own)
         ├─ finalize_ordering()           deterministic system order within phases
         ├─ ensure_root_node_exists_()
         └─ on_ready()                    game hook: MainScene builds camera/skybox/water/editor
   loop: Scene::on_variable_update(dt) → ecs_world.progress(dt) → phases → render submission
     └─ Application::finish()             Scene::on_exit(), unregister services
```

Notes:

- Structural ECS changes during iteration are forbidden. Use `Scene::queue_destroy_node()` and the
  task queue; the engine drains them in `PRE_FRAME`.
- Editor mode is decided in `main.cpp` (command line; forced on in Debug builds) and consumed by
  `MainScene::on_ready()` → `sea::editor::bootstrap_editor(*this)`.

## Resource → renderer pipeline

```
ResourceLoader::load<T>(path)          resolve data:// → pack + entry, ResourcePack::load
  → IResource (CPU data + Ref<T> deps)
  → IResource::prepare(Scene&)         build neutral descriptor, call RenderService
      Mesh            → MeshUploadDesc
      Image           → Texture2DDesc
      CubeMap         → TextureCubeDesc
      Shader          → shader_program_create(ShaderProgramDesc)
      Material        → material_create(MaterialCreateDesc) + set_param/texture
      AudioClip/Font  → no prepared representation
  → RID                                stored on the resource, consumed by components/systems
```

- `prepare()` is a **pull**: consumers call it at first use (or `LoadFlags::PREPARE`).
- `get_revision()` bumps on rebuild; consumers compare revisions to avoid re-preparing.
- The renderer never sees resource types — only descriptors and RIDs. Keep it that way.
- `register_video_plugin()` is a pure consumer: it prepares component resources and hands RIDs to
  `RenderService` spatial items.

### Texture colour space

Every uploaded texture is **sRGB-encoded LDR RGBA8**: `Image::prepare()` and `CubeMap::prepare()`
use `RGBA8_UNORM_SRGB`, so the GPU decodes samples to linear when a shader reads them and the
`RGBA8_UNORM_SRGB` camera target encodes them again on write. That round trip is the identity, which
means the *source* must already be sRGB-encoded.

`assetc` enforces this at the resource boundary: `load_image_rgba8_srgb()`
(`tools/asset_compiler/src/backends/stb/stb_image_load.*`) decodes 16-bit sources at full precision,
reads the PNG `sRGB`/`gAMA`/`iCCP` chunks, and applies linear→sRGB for linear-light sources before
storing `Image`/`CubeMap` data. Poly Haven's 16-bit PNGs need this — they carry a "Linear sRGB" ICC
profile with a gamma-1.0 TRC. Uploading those samples as sRGB makes a correct sky render 2–3× too
dark. Anything that builds an `Image` outside `assetc` must encode to sRGB itself.

## Ocean subsystem (`seaengine/src/water/`)

```
[Water] + [Water.Cascade*] in settings.cfg
  → register_water_sim(scene)          creates WaterSimComponent node + cameras/update system
  → WaveGenerator::init_gpu()          allocates spectrum/FFT textures + compute PSOs
  → WaveGenerator::update(dt)          per frame: JONSWAP spectrum → modulate → Stockham FFT
                                       → unpack → displacement + normal maps
  → water.slang material               binds displacementMap, normalMap, envMap (skybox),
                                       waterColor/foam/absorption/roughness, horizonDistance
  → create_water_clipmap(desc)         camera-centred LOD grid (base_spacing, cells, levels,
                                       chunk_cells, horizon); XZ-follow, Y-locked
  → Morph transition + horizon fade    hide LOD seams and the far clip
```

Constants live in `WaveGenerator` (`NUM_SPECTRA = 4`, `DEFAULT_MAP_SIZE = 512`,
`map_size` must match `MAX_MAP_SIZE` in the FFT shaders). Material parameters and the clipmap
description are config-driven; prefer adding a key over hard-coding.

Known limit (see `docs/adr/0001-world-precision.md`): the scene is float32 world space today while
`MainScene` sets `z_far = 500000` and the clipmap reaches ~450 km. Precision work is pending.

## Asset pipeline

- Raw sources: `seaengine/data/` (`shaders/`, `images/`, `fonts/`).
- `asset_pipeline` (ALL target) runs `assetc` once per top-level folder and writes
  `bin/<Config>/data/<folder>.pak` plus `manifest.txt`. Raw originals never ship.
- Compiled extensions: `.slang` → `.nshd`, images → `.nimg`, `.equirect` → `.ncbm`, fonts → `.nfnt`.
- Slang `#include` resolution reads raw sources via assetc `--search-root` (the data dir).
- `.ini` files are copied at build time (e.g. `settings.cfg` → next to the executable).

## Where to add things

| Task | Files |
|---|---|
| New engine source / public header | `ncore/src/CMakeLists.txt`, `ncore/include/CMakeLists.txt` |
| New ECS component | `ncore/include/ncore/runtime/components.h` (`NC_COMPONENT_API`) or app-local header (`NC_COMPONENT`) + unit in `TypeDB` via macros |
| New renderer capability | descriptor in `services/video/renderer/*`, then `RenderService` + `RenderStorage`; never expose resource types |
| New resource type | header under `runtime/resources/`, `prepare()`/`release()`, archive format id, `ncore.hpp`, both CMake lists |
| New app system/content | `seaengine/src/**` + list it in `seaengine/CMakeLists.txt` (add headers too: reflection codegen globs `src/**/*.h`) |
| New editor panel | `seaengine/src/editor/panels/` + register in `editor.cpp` |
| New config knob | `settings.cfg` + read via `get_app_ctx()->config` |
| New asset kind | `tools/assetc` backend + `scripts/compile_assets.py` |
