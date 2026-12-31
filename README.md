# SeaEngine

All-in-one development repository for SeaEngine, a large-scale ocean exploration sandbox.

In SeaEngine, you can freely explore Earth's oceans, from the serene surface of the Pacific to the deepest trench on the seafloor.

https://github.com/user-attachments/assets/23bbf487-b72f-46c1-96dc-4fa85a7c769f

## Build and run (Windows)

Requires CMake ≥ 4.3, Ninja, clang-cl (LLVM), and the Windows SDK. Project is developed with cross-platform support in mind but the main focus is still on Windows.

```powershell
cmake --preset windows
cmake --build --preset windows-debug
.\build\windows\bin\Debug\seaengine_d.exe            # editor (Debug forces it on)
.\build\windows\bin\Debug\seaengine_d.exe --editor   # explicit

cmake --build --preset windows-release
.\build\windows\bin\Release\seaengine.exe            # Explore Mode
```

Presets use Ninja Multi-Config, so Debug and Release share one build tree (`build/windows`).
Debug builds force Editor Mode on for now. ASAN is opt-in and lives in its own tree
(`cmake --preset windows-asan`).

## Documentation

There's currently no coherent documentation other than few markdowns scattered around the codebase. The agent-oriented docs (`AGENT.md`) might be the best one to look up right now to get a general feel and familiarity of the architecture but those are usually out of date as I seldom update them.

For NCORE framework specifically, see [ncore/docs](ncore/docs/). Doxygen is set up for it but not yet hosted anywhere (TODO).
