# ADR 0002 - Asset descriptors for the import pipeline

- **Status:** Implemented (descriptor direction). The original Phase 1 shape (a `.nimg` source
  descriptor at the compiled path) was superseded by the required `<source>.descriptor` sidecar
  during the 2026-12-22 resource-toolchain rewrite. See also ADR 0003.
- **Date:** 2026-12-07 (updated 2026-12-22)
- **Area:** `ncore/tools/common` (`nc::tools`), `ncore/tools/resource_compiler`,
  `ncore/tools/resource_server`, texture/shader/font import
- **Supersedes:** none

## Context

The asset pipeline treats the source file as the resource: `foo.png` compiles to
`foo.png.nimg`, `foo.slang` to `foo.slang.nshd`/`foo.slang.nmts`. Without a descriptor everything
about the import is hard-coded in the backend:

- `stb_image_load` always normalizes to sRGB-encoded RGBA8 (`NCORE`'s only texture format).
- The only authored knobs are the bytes of the source file itself.
- Dependencies are discovered in code. `get_additional_dependencies` scans Slang `#include`s; every
  other format reports only itself.
- There is nowhere to say "this image is linear", "flip its rows", or "this material's textures are
  these files".

The Esoterica `ResourceServer` we ported the cache/worker half from separates **identity** from
**file**:

- A resource is named by a path; its type comes from a descriptor or extension.
- Its source is an authored, versioned, tools-only descriptor holding import settings and
  references.
- The compiler turns descriptor + referenced raw data/resources into a compiled artifact.
- The descriptor declares compile dependencies (`compile_dependencies`) and install dependencies
  (`install_dependencies`); compiler-reported dependencies (Slang includes) add to them.
- The server stores direct edges in SQLite, writes them on success, deletes only the record on
  failure, and reverse-looks them up when a watched file changes.

We have the cache, database, workers, and reverse-edge fanout. This ADR adds the descriptor half.

## Decision

1. **Descriptors are tools-only authored data files.** They are not runtime objects, are never
   shipped, and do not change the resource loader, packs, or `Ref<T>` tags.

2. **Every compilable source requires a sibling `<source>.descriptor` sidecar.** There is no
   fallback or type inference: a missing sidecar, missing/invalid `type`, or unregistered type
   fails compilation (a missing `type` trips `NC_ASSERT_MSG` in `ResourceCompileContext`). The
   sidecar shares the source name plus `.descriptor` and is distinct from the compiled extension
   (`foo.png` + `foo.png.descriptor` → `foo.png.nimg`). Include-only files such as
   `water_common.slang` have no sidecar and are never compile roots.

3. **Descriptor dependencies complement the compiler hook, not replace it.** Authored dependencies
   (extra sources, referenced resources) come from the descriptor; format-internal dependencies
   (Slang includes) stay in the compiler. Both end up as edges in `compile_dependency`.

4. **The sidecar is SJSON parsed with `parse_var()` into `ResourceCompileDescriptor`.** This is
   tools-only and deliberately simple: required `type`, optional positive `version`,
   `compile_dependencies`, `install_dependencies`, and `options` (plus extra top-level members
   merged into options). There is no reflected polymorphic descriptor class; compilers select
   themselves through `ResourceCompilerRegistry::find_compiler(type)` and read compiler-specific
   options through the context/descriptor `Var` data. (ADR 0003's reflected serializer landed as
   `serialize_text`/`deserialize_text`, but the descriptor sidecar uses the SJSON/Var path.)

## Sidecar format

`seaengine/data/images/water.png.descriptor`:

```sjson
type = "Image"                              // required; matches IResourceCompiler::get_resource_name()
version = 1                                 // optional positive u32; participates in the hash
compile_dependencies = ["shaders/x.slang"]  // optional source-root-relative (or absolute) inputs
install_dependencies = ["data/..."]         // optional data/ fs::Path entries copied into NCRS header
options = { flip_y = false }                // optional object merged into compiler options
// Extra top-level members are also merged into options; explicit `options` wins on collision.
```

Rules:

- Reserved keys: `type`, `version`, `compile_dependencies`, `install_dependencies`, `options`.
- `type` selects the compiler; missing, wrong-typed, or unregistered `type` fails the compile.
- Relative `compile_dependencies` resolve against the source root; dependencies are normalized,
  deduplicated, and cycle-checked.
- `color_space` (`AUTO` inspects PNG metadata, `SRGB` treats samples as sRGB, `LINEAR` encodes
  linear light to sRGB) and `flip_y` are compiler options read by image/environment-map importers.
- `install_dependencies` travel into the compiled artifact header, not the DB.
- Extra top-level members are merged into options for forward-compatible import settings.
- Malformed text, a wrong field type, or a missing `type` fails with a diagnostic. The incremental
  compiler stores a failure record, preserving dependency edges where possible.

## Dependency flow

```
water.png ──watcher──► enqueue images/water.png (has descriptor → compile root)
   │                       └► dependents_of("images/water.png") = images/water.png
   └► compile images/water.png ──► images/water.png.nimg (artifact)
        edges: images/water.png → {images/water.png.descriptor, images/water.png, ...}
```

The hash covers the descriptor bytes, source bytes, compiler version, descriptor version, and
dependency hashes. Editing the raw file, its sidecar, or an included dependency recompiles exactly
the affected roots through reverse edges. Editing an included shader without a sidecar
(`water_common.slang`) hashes it as a raw dependency node (marker `0`) and invalidates only the
shader roots that include it.

## Alternatives considered

| Alternative | Why not |
|---|---|
| **Sidecar `<raw>.meta`** | Simple, but diverges from the descriptor model and has no place to declare output type or non-file dependencies. |
| **Descriptor as the only source; raw files live under `raw/`** | Cleaner data tree, but forces a migration and a reference index. A per-source sidecar keeps raw files as identity while making the descriptor mandatory. |
| **Same-stem descriptor at the compiled path (original Phase 1)** | `.nimg` text in the source tree is ambiguous with the compiled artifact and needs standalone-suppression rules. The `.descriptor` sidecar removes the ambiguity. |
| **Full `ResourceIdentity`/`DataPath` layer now** | Correct end state, but touches the loader, packs, `Ref<T>` tags, and the editor. Deferred. |
| **No descriptors, keep settings in backend code** | Every new asset type needs a tool rebuild, and per-asset settings/dependencies stay invisible. |

## Consequences

Positive:

- Import settings and dependency lists become authored data with no tool rebuild.
- Descriptor, source, and include edits recompile exactly the affected resource through the graph.
- The same mechanism covers images, environment maps, shaders, material shaders, and fonts.
- The runtime loader and `Ref<T>` boundary are untouched.

Negative / costs:

- Every compilable source is two files; forgetting the sidecar is a hard compile failure.
- The descriptor schema is flat SJSON/Var rather than a typed reflected class.
- Raw files with no sidecar are not compilable; only include-only dependencies may omit one.
- Install-dependency packaging validation is still deferred.

## Implementation scope (current)

- `ncore/tools/common/include/ncore_tools/resources/compile_descriptor.h` + source — sidecar parser.
- `ncore/tools/common/include/ncore_tools/resources/compiler_context.h` + source — dependency/hash
  tree, output derivation, descriptor/type validation.
- `ncore/tools/common/include/ncore_tools/resources/compiler.h` + registry — up-to-date check,
  compile wrapper, `save_resource()`.
- `ncore/tools/common/src/resources/compilers/` — `StbImageCompiler`, `EnvironmentMapCompiler`,
  `ShaderCompiler`, `MaterialShaderCompiler`, `TrueTypeFontCompiler`.
- `seaengine/data/**/<source>.descriptor` — sidecars for all 17 compilable sources;
  `shaders/compute/water_common.slang` and `shaders/materials/environment_common.slang` are
  include-only and sidecar-less.
- `ncore/tools/resource_compiler/` (`ncore-resourcec`), `ncore/tools/resource_server/`
  (`ncore-resourced`), and `seaengine/src/editor/io/resource_pipeline.*`.

Verification performed (2026-12-22):

1. Cold `COMPILE_ALL` through `ncore-resourced --ipc`: 17/17 compiled, 0 failures;
   `water_common.slang` is not a compile root.
2. Warm run: 17/17 skipped (up to date).
3. Editing `water_common.slang` rebuilt exactly the 5 shader roots that include it; restoring it
   rebuilt the same 5.
4. Debug build succeeds for `ncore`, `ncore-tools`, `ncore-resourcec`, `ncore-resourced`, and
   `SeaEngine`.

## Follow-ups

- Mesh descriptor/import backend.
- Install-dependency validation in pack generation once packs return.
- Editor descriptor authoring and dependency viewer (through the IPC protocol or a narrow API).
- Texture settings that need runtime support: mips, sampler modes, compression, max size.
- Typed/reflected descriptor schema if the flat SJSON/Var shape becomes a constraint.

## References

- Esoterica: `Code/EngineTools/Resource/ResourceDescriptor.h`, `ResourceCompiler.h`,
  `ResourceCompilerContext.cpp`, `ResourceCompilationDatabase.cpp`, `ResourceServer.cpp`.
- `ncore/tools/common/include/ncore_tools/resources/{compile_descriptor,compiler_context,compiler,compile_database}.h`
- `ncore/tools/resource_compiler/main.cpp`, `ncore/tools/resource_server/src/main.cpp`
- `.scratch/resource-toolchain-wiring.md`
- `docs/adr/0003-resource-system.md`, `docs/architecture.md`, `AGENTS.md`
