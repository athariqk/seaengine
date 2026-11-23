# SeaEngine

All-in-one development repository for SeaEngine, a large-scale ocean exploration sandbox.

In SeaEngine, you can freely explore Earth's oceans, from the serene surface of the Pacific to the deepest trench on the seafloor. Everything is grounded in real scientific data.

## Build and run (Windows)

Requires CMake ≥ 4.3, Ninja, clang-cl (LLVM), and the Windows SDK. Project is developed with cross-platform support in mind but the main focus is still on Windows.

```powershell
cmake --preset windows-debug
ninja -C build/windows-debug seaengine
.\build\windows-debug\bin\Debug\seaengine_d.exe            # editor (Debug forces it on)
.\build\windows-debug\bin\Debug\seaengine_d.exe --editor   # explicit

cmake --preset windows-release
ninja -C build/windows-release seaengine
.\build\windows-release\bin\Release\seaengine.exe           # Explore Mode
```

Debug builds force Editor Mode on for now. ASAN is opt-in
(`-DSE_ENABLE_ASAN=ON`).

## Documentation

There's currently no coherent documentation other than few markdowns scattered around the codebase. The agent-oriented docs (`AGENT.md`) might be the best one to look up right now to get a general feel and familiarity of the architecture but those are usually out of date as I seldom update them.

For NCORE Engine specifically, see [ncore/docs](ncore/docs/). Doxygen is set up for it but not yet hosted anywhere (TODO).
