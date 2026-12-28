# ADR 0003 - Full resource system: identity, descriptors, and runtime

- **Status:** Partially implemented (updated 2026-12-22). Identity, required descriptor sidecars,
  the `NCRS` header, the `ResourceLoader`/`ResourceSaver` services, and the offline compiler/watcher
  toolchain are implemented. The separate `ResourceSystem`/`IResourceProvider` split, async loading,
  packs/manifests, bundler, and editor descriptor inspection remain deferred.
- **Date:** 2026-12-07 (updated 2026-12-22)
- **Area:** `ncore/filesystem`, `ncore/io`, `ncore/services`, `ncore/tools`, editor resource pipeline,
  packaging (deferred)
- **Amends:** ADR 0002
- **Supersedes:** none

## Context

ADR 0002 adopted Esoterica's descriptor concept pipeline-first, but deliberately left the identity
and runtime layers alone. The direction is to port or adapt the whole resource system, keeping
what already works.

SeaEngine is closer to Esoterica than a greenfield port suggests:

| Layer | Esoterica | SeaEngine before the rewrite | SeaEngine now |
|---|---|---|---|
| Identity | `ResourceID` = `DataPath` + type from extension; sub-resources `parent.ext:child.ext` | `DataPath` with `data/`, lowercasing, `:` syntax | `fs::Path` (lowercased, `data/`/`user/` prefixes); no sub-resource syntax |
| Authored source | reflected, versioned descriptor; compile + install deps | raw bytes; Phase 1 INI/reflected descriptor | required `<source>.descriptor` SJSON sidecar |
| Compiled artifact | header: version, type, source hash, install deps | header: format id, version, payload size | `NCRS` v1: magic, container version, type id, resource version, source hash, install deps, payload-to-EOS |
| Runtime | `ResourceSystem` + records + providers + staged requests | blocking `ResourceLoader` + `Ref<T>` | `ResourceLoader` `IService` with records/states/events, loose `FileSystem` |
| Ownership | `TResourcePtr` / requester refs | intrusive `Ref<T>` | intrusive `Ref<T>` (kept) |
| Providers | local + network | local only | local loose files only (packs deferred) |
| Compiler | `Compiler` registry, descriptor context, dependency builder | per-format `IAssetFormatCompiler`, descriptor-lite | `ResourceCompilerRegistry`, `ResourceCompileContext`, dependency hash tree |
| Packaging | install deps resolved when building bundles | one `.pak` per top-level data folder | deferred; `bundler` excluded from the build |

Decisions already made (2026-12-07):

1. **Keep `Ref<T>` as the owning handle**; put resource loading/caching underneath it.
2. **Tools-only descriptors.** Start with a JSON/SJSON subset.
3. **Local provider only**; keep the provider interface open for a network provider later.
4. **Milestones run M0 → M1 → M2 → M4 → M5.** Async (M3) is deferred.
5. **No backward compatibility.** The header format is replaced outright; existing artifacts are
   rebuilt rather than read through a legacy path.

Things this ADR keeps rather than replaces: content-hash up-to-date checks, the SQLite compilation
database and reverse edges, persistent `ncore-resourcec --worker` processes, sRGB import
normalization, the `prepare()` / renderer-neutral descriptor boundary, in-place reload,
`fs::Path`, and the reflection/TypeDB layer.

## Decision (as implemented)

### 1. Identity stays `fs::Path`

No parallel identity type. A resource is named by `fs::Path` (lowercased, `data/` or `user/` prefix).
The compiled format is the `ResourceTypeId` read from the artifact header and declared in the
descriptor's `type` field; tools map resource type names to compilers via
`ResourceCompilerRegistry`.

Compiled output preserves the source-root-relative path (including the source filename and its
extension) and appends the compiled format id:

```
shaders/compute/fft_compute.slang  ->  <out>/shaders/compute/fft_compute.slang.nshd
shaders/materials/water.slang      ->  <out>/shaders/materials/water.slang.nmts
images/water.png                   ->  <out>/images/water.png.nimg
fonts/SpaceGrotesk-SemiBold.ttf    ->  <out>/fonts/SpaceGrotesk-SemiBold.ttf.nfnt
```

There is no sub-path `_` flattening in the current runtime (no asset uses sub-paths). At runtime
`ResourceLoader::resolve_path()` accepts the extensionless source path used at call sites and
appends `.<format-id>`; an explicit compiled path is accepted when its extension matches a
registered format and the file exists.

### 2. Descriptors are tools-only sidecars

A descriptor is an authored SJSON file `<source>.descriptor` next to the source (ADR 0002). It is
never shipped. It is parsed by `ResourceCompileDescriptor` into:

| Field | Meaning |
|---|---|
| `type` | **Required** resource type name matching `IResourceCompiler::get_resource_name()`; selects the compiler. Missing/invalid/unregistered fails (missing `type` asserts). |
| `version` | Optional positive `u32`; participates in the hash. |
| `compile_dependencies` | Extra authored inputs (source-root-relative or absolute). |
| `install_dependencies` | `data/...` `fs::Path` entries copied into the artifact header and loaded before `READY`. |
| `options` | Optional object of compiler-specific import settings (e.g. `flip_y`, `color_space`). Extra top-level members merge here; explicit `options` wins. |

There is no fallback or standalone raw compile. Include-only dependencies (e.g.
`water_common.slang`) omit a sidecar and are hashed directly as raw dependency nodes when referenced
by a root. `serialize_text`/`deserialize_text` exist as reflected text helpers, but the descriptor
sidecar uses `parse_var()`'s SJSON subset.

### 3. Reflected text serializer (landed separately)

`ncore/io/text_serialization.h` provides `serialize_text` / `deserialize_text` over
`types::RecordInfo` (strict JSON output; SJSON superset input with `$type` support). It is used for
reflected data, not for descriptor sidecars.

### 4. Compiled header v1 (`NCRS`)

```
magic "NCRS" | u32 container_version (CURRENT_VERSION = 1) | u32 type_id |
u32 resource_version | u64 source_hash | u32 install_dep_count |
[u16 length + UTF-8 path]* | payload ... to end of stream
```

- There is no v1/v0 read fallback: the old format/version/payload-size layout is replaced and
  artifacts are rebuilt.
- `install_dependencies` are `fs::Path` values (`data/...`), length-prefixed UTF-8; the loader
  resolves them before the resource is marked `READY`.
- `source_hash` is the combined dependency-chain hash, stored for diagnostics/staleness; the SQLite
  DB remains the build-time source of truth.
- There is no payload-size field; the payload runs to end-of-stream.
- `IResourceFormatLoader::load(path, ResourceHeader* = nullptr)` returns the header so the runtime
  sees install deps without a second parse.

### 5. Runtime: `ResourceLoader` service with records (no separate `ResourceSystem` yet)

The separate `ResourceSystem` / `IResourceProvider` split was **not** added. `ResourceLoader` is
an `IService` provided at startup and directly owns:

- `Record`s keyed by `fs::Path` (header, state, handle, live `Ref<IResource>`),
- the RID cache and reverse handles,
- the load/reload event queue.

`ResourceState` is `UNLOADED → QUEUED → LOADING → WAITING_INSTALL → READY`, or `FAILED`. A record
reaches `READY` only after every install dependency is `READY` and its own `IResource::install()`
has been attempted. Failure is recorded and logged, never thrown.

`ResourceLoader::load(path, LoadMode, type)` / `load<T>(path)` blocks until load and install
dependencies complete:

- `CACHED` — return the cached handle if present;
- `REPLACE` — load a fresh object into a new slot; the old RID is retired and a `LoadEvent` carries
  it in `replaced` (if the load fails, the previous resource is kept);
- `REFRESH` — reload fresh data into the live object via `refresh_from()` + `mark_reloaded()`,
  re-runs `install()`, keeping the RID valid and emitting `ReloadEvent`; a failed refresh keeps the
  record `READY`.

`ResourceLoader` is injected with the `AppContext*` and runs `IResource::install()` as the final
load/reload stage (best effort: non-GPU resources may have no installed representation, and the
renderer may not be ready yet). `install()` stays idempotent and main-thread only; consumers still
call it for in-memory resources, device-reset recovery, and dependency/revision propagation.
A `CACHED` `load()` also attempts an ensure-install so a resource loaded before the renderer was
ready can materialize later.

`find(path)` resolves a cached RID without emitting an event; `find_handle(resource)`,
`get(rid)`, `unload_resource(rid)`, and `unload_all()` round out the API. `ResourceLoader` reads
through the process-global `FileSystem` (PhysicsFS wrapper): `Application::init()` mounts `./data`
at `data/` and the user dir at `user/` (only `user/` writable). There are no packs, manifests, or
`prefer_loose` in the runtime yet.

`ResourceSaver` is also an `IService`; `save(resource, path, meta)` is non-static and dispatches to
the saver for the resource's format id. `ResourceFormatSaverBinary::serialize_resource()` builds
`NCRS` bytes publicly; its `save()` writes through `FileSystem` (`user/` only). Offline compilation
writes physical files via `IResourceCompiler::save_resource()` (`serialize_resource()` +
`std::ofstream`); there is no `save_physical`.

### 6. Compile pipeline

- `ncore-tools` (`ncore/tools/common/`, namespace `nc::tools`) holds `ResourceCompileContext`,
  `ResourceCompileDescriptor`, `IResourceCompiler`, `ResourceCompilerRegistry`,
  `ResourceCompileDatabase`, hashing (`Fnv1a64`), watcher, `worker_protocol` (NCA1), and the
  header-only `server_protocol` (NCD1).
- `ncore-resourcec` is the single-file CLI and persistent `--worker` process; `ncore-resourced` is
  the watcher daemon and `--ipc` editor server. Old names (`ncore-assetc`, `ncore-assetd`) are
  retired.
- Compilers: `StbImageCompiler` (`Image`), `Texture2dCompiler` (`Texture2d`),
  `EnvironmentMapCompiler` (`EnvironmentMap`), `ShaderCompiler` (`Shader`),
  `MaterialShaderCompiler` (`MaterialShader`), `TrueTypeFontCompiler` (`Font`).
- Dependencies = descriptor `compile_dependencies` + compiler-reported
  `get_additional_dependencies()` (Slang `#include` scan). Both become direct SQLite edges; the
  dependency builder deduplicates and detects cycles with the chain reported. Nested dependencies
  without a sidecar are raw-hashed nodes (marker `0`) with no output.
- Combined hash (`ResourceCompileInfo::calculate_combined_hash()`): node-kind marker,
  `compiler_version`, descriptor `version`, raw `<source>.descriptor` bytes, source hash, and
  dependency hashes. `ResourceCompileContext::get_resource_hash()` returns it.
- Up-to-date check skips only when force is off, the DB is open, the stored hash/output match, and
  the physical output exists. `compile()` writes success (record + edges) or failure
  (`store_failure`, preserving edges where possible) records.
- SQLite tables: `compiled_resource(resource, output, source_hash)`,
  `compile_dependency(resource, path)`, `meta(key, value)`. Keys are lowercased
  source-root-relative; outputs are output-root-relative. Opening validates `schema_version = "1"`
  and `compiler_fingerprint` (executable size + mtime by default on Windows); changes clear
  compiled records while keeping dependency edges. `store()` evicts any other record claiming the
  same output.
- Install dependencies travel in the artifact header, not the DB. A packaging validation step is
  still deferred.

### 7. Packaging (deferred)

Packs are **not** built right now. `ncore/tools/common/include/ncore_tools/resources/bundler.h` and
its source remain in the tree untouched but are excluded from the library build. The runtime is
loose-only. Pack layout, manifest mounting, and install-dependency validation are deferred until
packs return.

## Gap matrix (current)

| Concern | Esoterica | SeaEngine now | Action |
|---|---|---|---|
| Resource identity | `ResourceID` | `fs::Path` (lowercased, `data/`/`user/`) | **Adapted** — no separate `DataPath` type |
| Type token | type from extension | `ResourceTypeId` (FourCC string) + descriptor `type` | **Implemented** — registry maps type name to compiler |
| Sub-resources | `parent.ext:child.ext` | none | Deferred (no current asset uses sub-paths) |
| Descriptor | reflected `IDataFile` XML | required `<source>.descriptor` SJSON sidecar | **Implemented** |
| Compile deps | descriptor + compiler hook | descriptor + compiler hook | **Implemented** |
| Install deps | descriptor + header | descriptor + `NCRS` header | **Implemented** (packaging validation deferred) |
| Artifact header | version/type/hash/deps | `NCRS` v1, payload-to-EOS | **Implemented** — no legacy read path |
| Runtime cache | records + providers + requests | `ResourceLoader` service with records + RID cache | **Adapted** — provider/system split deferred |
| Install stage | loader `Install()` after deps | loader calls `IResource::install(AppContext&)` after deps; pullable for in-memory resources/reset | **Adapted** |
| Ownership | `TResourcePtr` | `Ref<T>` | **Kept** |
| Async | staged requests | synchronous/blocking | Deferred |
| Providers | local + network | loose `FileSystem` only | Packs/network deferred |
| Compiler | registry + context | registry + context + dependency hash tree | **Implemented** |
| Up-to-date check | mtime + compiler version | content hash + DB fingerprint | **Kept** |
| DB / workers | SQLite + persistent workers | SQLite + persistent `ncore-resourcec --worker` | **Kept** |
| Packaging | bundle install deps | deferred; `bundler` excluded | Deferred |
| Editor | browser, descriptor tools | `AssetPipeline` IPC client + read-only Assets panel; hot reload | **Partially implemented** — descriptor browsing/editing deferred |

## Milestone status

- **M0 — Reflected text + descriptor model:** done (and superseded in shape): the descriptor sidecar
  is SJSON parsed into `ResourceCompileDescriptor`, with `type` required; reflected text helpers
  landed as `serialize_text`/`deserialize_text`.
- **M1 — Identity + header:** done with adjustments: identity is `fs::Path`; header is `NCRS`
  container v1 without payload size; tool registry maps type names to compilers.
- **M2 — Runtime loader:** partially done: `ResourceLoader` is an `IService` with records, states,
  install-dependency ordering, `LoadMode::REPLACE`/`REFRESH`, and events. The separate
  `ResourceSystem`/`IResourceProvider` split was not added; reads go through loose `FileSystem`.
- **M3 — Async load:** deferred.
- **M4 — Compiler registry + descriptor rollout:** done for Image, EnvironmentMap, Shader, MaterialShader,
  and Font; mesh import remains deferred. Cycles are reported, not hung. The INI parser is gone.
- **M5 — Packaging + editor view:** deferred for packaging/descriptor inspection; the editor
  instead gained the out-of-process `ncore-resourced --ipc` `AssetPipeline` and live in-place
  `LoadMode::REFRESH` hot reload for cached resources.

## Costs and risks

- **No compatibility budget.** Replacing the header and descriptor formats outright means old
  artifacts are discarded, not read; rebuild after format changes.
- **Editor coupling.** `SeaEngine` links only `ncore` and does not link `ncore-tools`. The editor
  includes only the header-only `server_protocol.h`; future descriptor tooling must stay on IPC or
  expose a narrow API.
- **Packaging gap.** Runtime is loose-only; `bundler` is untouched and excluded from the build.
- **Hot-reload limits.** Only resources already cached in `ResourceLoader` are refreshed; derived
  derived resources are not recursively rebuilt, and shaders are the fully
  the fully supported case.
- **Slang search paths.** Slang search paths are baked as `materials` and `compute`; reuse
  `default_search_paths[]` if the registry grows.

## Out of scope (deferred)

- Network resource provider and async/off-thread loading.
- `TResourcePtr` / requester-counted handles.
- Packs, manifests, bundler integration, and install-dependency validation at pack time.
- `ResourceSystem`/`IResourceProvider` split under `ResourceLoader`.
- XML / `IDataFile` parity and hot-reload upgrades of old descriptor versions.
- Rendering-side changes: `install()` pragmatics and the renderer descriptor boundary stay as-is.
- Editor write support for descriptors.

## Verification

Repo-level verification remains build + smoke (no test suite at the root):

```powershell
cmake --build --preset windows-debug
.\build\windows\bin\Debug\SeaEngine_d.exe --editor
cmake --build --preset windows-release
.\build\windows\bin\Release\SeaEngine.exe
```

Toolchain smoke: `ncore-resourced --root ../../../../seaengine/data --outdir data --compile-all`
(or the editor pipeline) compiles all sidecar-backed sources, a warm run skips up-to-date outputs,
and editing an included shader rebuilds only its dependents. Watch logs under `user/logs/` for
`ERROR`/`FATAL`. Keep `AGENTS.md`, `docs/architecture.md`, and `GLOSSARY.md` in sync.

## References

- Esoterica: `Code/Base/Resource/{ResourceID,ResourceSystem,ResourceLoader,ResourceRecord,IResourceProvider,ResourceHeader}`, `Code/EngineTools/Resource/{ResourceDescriptor,ResourceCompiler,ResourceCompilerContext,ResourceCompilationDatabase}`
- `ncore/include/ncore/filesystem/{filesystem,path}.h`
- `ncore/include/ncore/io/{resource,resource_format_binary,resource_header,resource_factory,text_serialization}.h`
- `ncore/include/ncore/services/{resource_loader,resource_saver}.h`
- `ncore/tools/common/include/ncore_tools/resources/{compile_descriptor,compiler_context,compiler,compiler_registry,compile_database,worker_protocol,server_protocol}.h`
- `ncore/tools/resource_compiler/main.cpp`, `ncore/tools/resource_server/src/main.cpp`
- `seaengine/src/editor/io/resource_pipeline.*`
- `.scratch/resource-toolchain-wiring.md`
- `docs/adr/0002-asset-descriptors.md`, `docs/architecture.md`
