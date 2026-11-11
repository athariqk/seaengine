# ADR 0001 — World precision and camera-relative rendering

- **Status:** Accepted (direction). Not implemented yet.
- **Date:** 2026-11-09
- **Area:** `ncore` transform/camera/render submission, `seaengine` water clipmap, future terrain
- **Supersedes:** none

## Context

SeaEngine targets a seamless ocean from centimetre-scale detail up to Earth-scale distances
(`docs/seaengine-vision.md`). Today the code is entirely `float` world space:

- `Transform3DComponent.translation` is `Vec3f`, `global` is a `Mat4` of floats
  (`ncore/include/ncore/runtime/components.h`).
- `MainScene` sets the camera to `z_near = 1.0`, `z_far = 500000` (`seaengine/src/main_scene.cpp`).
- The water clipmap uses `base_spacing = 3.5 m` and `horizon = 450000 m`
  (`seaengine/src/water/water_mesh.h`, `seaengine/seaengine.ini`).
- There is no floating origin, no rebasing, and no camera-relative submission anywhere in the tree.

IEEE-754 `float` has a 24-bit significand, so positional ULP grows with magnitude:

| Distance from origin | float32 ULP |
|---|---|
| 1 km | ~0.06 mm |
| 450 km (water horizon) | ~3.1 cm |
| 40 000 km (Earth circumference) | ~4 m |

Consequences already latent in the current build:

- Vertex swimming / camera jitter once the camera moves far from the origin (visible at the
  clipmap horizon, guaranteed at world scale).
- Depth precision collapse: a 1 → 500 000 near/far ratio in a float depth buffer produces heavy
  z-fighting on the water surface and any future seabed geometry.
- Physics/audio/picking/gizmos all inherit the same error, because they consume the same floats.

SpaceEngine solves a harder version of this (27 orders of magnitude) with hierarchical reference
frames plus floating origin plus logarithmic depth. SeaEngine spans roughly 7 orders of magnitude
(mm → Earth circumference), so the full hierarchy is unnecessary; a single uniform scheme suffices.

## Decision

1. **Simulation space is double precision.**
   World positions are stored as `double` (or as `float` local + `double` anchor; see 2). All
   distance subtraction, culling bounds, and long-range math happen in `double`.

2. **Transforms stay local-float with a double world anchor.**
   `Transform3DComponent.translation/rotation/scale` remain `float` local values (small magnitudes,
   good for GPU and authoring). A scene/world anchor (`double` origin) plus the node's accumulated
   double offset yields the authoritative world position. Editors and serialization keep the
   authored float locals unchanged.

3. **The renderer receives camera-relative floats.**
   Before submission, world positions are expressed as `double world - double camera_world`, then
   narrowed to `float`. The renderer never sees absolute world coordinates. The per-frame scene
   data carries the (already subtracted) camera origin, so shaders can reconstruct
   camera-relative space consistently.

4. **Reversed-Z with an infinite far plane.**
   Use a reversed depth range and an infinite projection far plane, keeping `z_near` modest
   (0.1–1.0 m). No logarithmic depth buffer: it exists to span astronomical ranges, which we don't
   have, and it complicates every shader that touches depth.

5. **Everything that consumes positions uses the same rule.**
   Culling, picking, gizmos, audio listener/emitters, and future physics adapt by taking
   `double` world positions at the engine boundary and converting to camera-relative (or local)
   floats only at their own backend boundary. Box2D-style float-only backends receive local or
   camera-relative values, never absolute world positions.

## Alternatives considered

| Alternative | Why not |
|---|---|
| **Floating-origin rebasing** (shift all entities when the camera travels far) | Works, but every subsystem that caches a position must cooperate (physics bodies, audio, editor snapshots/undo, streaming bookkeeping). Failure mode is a slow leak of stale offsets, not a compile error. |
| **Hierarchical reference frames** (per-body/per-region frames, SpaceEngine-style) | Correct for a universe simulator; overkill for one planet with one gravity well and one surface. Adds a frame graph to every transform query. |
| **Stay float-only, keep the world small** | Contradicts the vision's seamless, Earth-scale exploration. Would cap the sandbox at a few hundred km with visible jitter. |
| **Logarithmic depth** | Solves the same problem, but every depth-reading shader needs the encoding. Reversed-Z + infinite far plane is nearly free with the current RHI and fixes the actual range we have. |

## Consequences

Positive:

- Absolute positions can be kilometres from the origin with no jitter, because only small
  camera-relative numbers reach the GPU.
- No world-shifting side effects: entities keep stable identities and authored coordinates.
- Editor, snapshots, and future streaming all keep working on authored values.
- Depth precision is uniform and good for a 0.1 m → 100 km view.

Negative / costs:

- Every "position minus position" call site must be audited: mixing `float` world positions with
  `double` anchors silently loses precision.
- `Mat4` stays float; any double-precision matrix work needs explicit helpers.
- Renderer API grows a camera-origin concept (scene data + spatial item submission).
- Physics backends that are float-only need a conversion boundary and their own local frames.

## Implementation sketch (when picked up)

1. Add `WorldPosition` / anchor helpers in `ncore` (proposed location: `ncore/structs/`).
2. Extend `Transform3DComponent` with a double anchor (or scene-level anchor + double node offset),
   keeping `translation` float and `global` derived.
3. Plumb a camera-relative origin through `RenderService` spatial submission and `scene_data`.
4. Switch projection to reversed-Z + infinite far (Diligent: depth range 1→0, compare `GREATER`).
5. Audit consumers: `register_video_plugin`, water clipmap follow, debug overlays, editor gizmos,
   picking, audio.
6. Add a smoke check: place the camera at ±20 000 km and verify no jitter/z-fighting at the
   450 km water horizon.

## References

- `ncore/include/ncore/runtime/components.h` (`Transform3DComponent`, `CameraComponent`)
- `seaengine/src/main_scene.cpp` (camera setup, water wiring)
- `seaengine/src/water/water_mesh.h`, `seaengine/seaengine.ini` (`[Water]`)
- `docs/architecture.md` (module map), `GLOSSARY.md` (water clipmap terms)
