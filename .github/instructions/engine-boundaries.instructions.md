---
name: Engine Boundaries
description: "Use when modifying engine (ncore) or app (seaengine) code. Enforces dependency boundaries and prevents edits to vendored trees and build outputs."
applyTo: "ncore/**,seaengine/**,tools/**,CMakeLists.txt,CMakePresets.json"
---
# Engine Boundaries

Non-negotiable boundaries for engine and app work (see `AGENTS.md` and `docs/architecture.md`):

- Never edit anything under `build/` — it is generated CMake/Ninja output.
- Never edit vendored trees: `ncore/external/**`, `seaengine/external/**`.
- Never add features under `legacy/**` — archived prototypes, not built.
- `ncore` must never include or link `seaengine`. Engine code stays generic and reusable.
- `ncore/services/**` must not include `ncore/runtime/**`. The only documented exception is the
  offline asset compilers under `services/io/asset_compiler.h`.
- The renderer must not see resource types: resources build neutral descriptors
  (`MeshUploadDesc`, `Texture2DDesc`, `MaterialCreateDesc`, …) and call `RenderService`.
- Do not put `NCAPI` on template classes (`Ref<T>`, `PagedPool<T>`, `RIDPool<T>`, `RingBuffer<T>`,
  `SlotIterator`, `VectorClass`).

Before making changes:

1. Confirm the target files are not inside `build/`, `legacy/`, or a vendored `external/` tree.
2. Read the module map in `docs/architecture.md` and use `GLOSSARY.md` vocabulary.
3. Keep changes incremental with a clear migration path; add new files to the correct CMake list.
4. Validate with the flow in `AGENTS.md` (`ninja -C build/windows-debug seaengine`).
