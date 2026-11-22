# SeaEngine

All-in-one repository for **SeaEngine**, a large-scale ocean exploration sandbox: a seamless,
SpaceEngine-inspired ocean you can dive into, surface from, and wander without loading screens.

## Status

Pre-alpha (0.1). The ocean surface (FFT wave cascades + camera-centred clipmap), free-cam exploration,
and an in-binary editor work today. Bathymetry, streaming world cells, depth zones, and the creature
gameplay are ahead. See `docs/seaengine-vision.md` for direction.

## Layout

```
ncore/       Engine library (nc::): ECS runtime, resources, renderer/services, reflection
seaengine/   App (sea::): MainScene, water simulation, editor module -> target `seaengine`
tools/       Build-time tooling: cppreflector, assetc
legacy/      Archived prototypes (not built)
docs/        Vision, architecture, ADRs, agent docs
.scratch/    Specs and issue tickets (archived specs under .scratch/archive/)
```

## Build and run (Windows)

Requires CMake ≥ 3.20, Ninja, clang-cl (LLVM), and the Windows SDK.
Visual Studio 2019 (with the CMake component + LLVM toolchain) is supported via CMakePresets.json (schema v2).

```powershell
cmake --preset windows-debug
ninja -C build/windows-debug seaengine
.\build\windows-debug\bin\Debug\seaengine_d.exe            # editor (Debug forces it on)
.\build\windows-debug\bin\Debug\seaengine_d.exe --editor   # explicit

cmake --preset windows-release
ninja -C build/windows-release seaengine
.\build\windows-release\bin\Release\seaengine.exe           # Explore Mode
```

Debug builds force editor mode on for now; Explore Mode needs a Release/Dist build. ASAN is opt-in
(`-DSE_ENABLE_ASAN=ON`). Details, targets, and workarounds: `AGENTS.md`.

## Documentation

| Doc | Contents |
|---|---|
| `docs/seaengine-vision.md` | Product vision and pillars |
| `docs/architecture.md` | Module map, dependency rules, frame flow, water pipeline |
| `GLOSSARY.md` | Canonical vocabulary |
| `docs/adr/` | Architecture decision records |
| `AGENTS.md` | Build/run commands and conventions for contributors (human or agent) |
| `docs/agents/` | Issue-tracker and domain-doc conventions |
