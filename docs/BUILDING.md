# Building and testing

**Language:** English · [Türkçe](tr/BUILDING.md)

This guide covers the tools and commands needed to configure, build, and test Stratium Engine on Windows.

## Requirements

- Windows
- CMake 3.21 or newer (the CMake bundled with CLion is supported)
- A C++20-capable compiler
- Ninja
- Internet access on the first configure to fetch dependencies
- For the LuaJIT backend: MinGW, `mingw32-make`, and POSIX shell utilities (for example, Git for Windows)

SDL3, GLM, Jolt Physics, Box2D, miniaudio, sol2, and the selected Lua runtime are fetched at pinned revisions by CMake. SDL3 and GLM do not need to be installed separately.

## GitHub Actions toolchain

The `windows-debug` and `windows-release` GitHub Actions jobs initialize the MSVC Developer environment and configure Ninja with `CMAKE_C_COMPILER=cl`, `CMAKE_CXX_COMPILER=cl`, and `STRATIUM_LUA_BACKEND=LUA54`. The CI gates therefore use MSVC and Lua 5.4; this does not change the locally selectable Lua backends described below.

The SDL_GPU renderer uses the Vulkan backend. The Vulkan SDK is not required to configure or build; if installed, `glslc` can recompile GLSL shaders. Without it, the precompiled SPIR-V shaders in the repository are used. A Vulkan-capable graphics driver is required at runtime.

## With CLion

Select the `windows-debug` or `windows-release` CMake preset. CLion's bundled CMake and Ninja can be used.

## With PowerShell

Use the tools bundled with CLion to configure and build Debug:

```powershell
$cmake = "$env:LOCALAPPDATA\Programs\CLion\bin\cmake\win\x64\bin\cmake.exe"
$ninja = "$env:LOCALAPPDATA\Programs\CLion\bin\ninja\win\x64\ninja.exe"
& $cmake --preset windows-debug -DCMAKE_MAKE_PROGRAM="$ninja"
& $cmake --build --preset windows-debug
```

For Release, replace `windows-debug` with `windows-release`.

## Lua Runtime/Framework sample

The Runtime executable is the Alpha Framework entry point. It starts a project containing `main.lua`; no game-specific C++ host or Editor UI is required. CMake exposes `StratiumEngine.Runtime.App` for the 2D sample and `StratiumEngine.Runtime.App.Lua3D` for the separate 3D sample; both read `main.lua` directly from their source project, so Lua edits take effect on the next launch without relinking. Select either executable target in CLion to run that sample. The 2D sample draws a quad and quits on Space; the 3D sample selects a perspective camera and creates a model instance from its embedded glTF cube. A Vulkan-capable graphics driver is required to run either sample:

```powershell
& $cmake --build --preset windows-debug --target StratiumEngine.Runtime.App StratiumEngine.Runtime.App.Lua3D
& .\out\build\windows-debug\modules\runtime\StratiumEngine.Runtime.exe --frames=120
& .\out\build\windows-debug\modules\runtime\StratiumEngine.Runtime.Lua3D.exe --frames=120
```

## Vulkan demos

The 2D renderer, 2D physics, perspective 3D renderer, and 3D physics examples are built by default. All open real SDL_GPU Vulkan windows:

```powershell
& $cmake --build --preset windows-debug --target StratiumEngine.2D.Renderer.Demo StratiumEngine.2D.Demo StratiumEngine.3D.Demo StratiumEngine.3D.Physics.Demo
& .\out\build\windows-debug\examples\StratiumEngine.2D.Renderer.Demo.exe
& .\out\build\windows-debug\examples\StratiumEngine.2D.Demo.exe
& .\out\build\windows-debug\examples\StratiumEngine.3D.Demo.exe
& .\out\build\windows-debug\examples\StratiumEngine.3D.Physics.Demo.exe
```

The 2D renderer example demonstrates alpha-blended colored shapes, Transform matrices, and draw ordering. The 2D physics example draws a Box2D-driven box; the 3D renderer example draws a perspective rotating cube and an ECS `MeshRender` triangle. The 3D physics example simulates boxes and a sphere colliding with a static floor using Jolt, then renders their ECS Transforms. Pass a frame limit for an automated smoke run; the 3D physics example also verifies physics advancement and Transform synchronization:

```powershell
& .\out\build\windows-debug\examples\StratiumEngine.2D.Renderer.Demo.exe --frames=120
& .\out\build\windows-debug\examples\StratiumEngine.2D.Demo.exe --frames=120
& .\out\build\windows-debug\examples\StratiumEngine.3D.Demo.exe --frames=120
& .\out\build\windows-debug\examples\StratiumEngine.3D.Physics.Demo.exe --frames=120
```

To omit examples from the build, configure CMake with `-DSTRATIUM_BUILD_EXAMPLES=OFF`.

The Editor source and build targets are kept on the `editor-dev` branch and are frozen until Beta. They are intentionally absent from this branch; see the [Editor preparation notes](EDITOR_PREPARATION.md) for the architecture and historical feature overview.

## Selecting a Lua backend

`STRATIUM_LUA_BACKEND` accepts:

- `AUTO` (default): LuaJIT 2.1 when MinGW, `mingw32-make`, and a POSIX shell are available; otherwise Lua 5.4.8.
- `LUAJIT`: explicitly selects LuaJIT. Currently requires MinGW and a POSIX shell; Git for Windows shell is searched automatically.
- `LUA54`: selects standard Lua 5.4.8.

To select Lua 5.4, add `-DSTRATIUM_LUA_BACKEND=LUA54` to the CMake configure command. The LuaJIT `lua51.dll` must be deployed next to the application executable.

## Isolated LuaJIT DSL validation

The experimental DSL build is isolated from the MSVC/Lua 5.4 Framework presets. For local PowerShell builds, put the MSYS2 MINGW64 GCC/G++, Ninja, `mingw32-make`, and POSIX shell tools on `PATH`; the dedicated CI job runs from the MSYS2 shell. The preset uses its own `out\build\windows-luajit-dsl` directory; never reuse an MSVC or Lua 5.4 build cache.

Run the compiler frontend and CLI tests first, then build and test the LuaJIT scripting/Runtime integration:

```powershell
cmake --preset windows-luajit-dsl
cmake --build --preset windows-luajit-dsl --target StratiumEngine.DSLCompiler.CLI StratiumEngine.DSLCompiler.Tests
ctest --test-dir out\build\windows-luajit-dsl --output-on-failure -R '^StratiumEngine\.DSLCompiler\.'
cmake --build --preset windows-luajit-dsl --target StratiumEngine.Runtime.App.Lua2D StratiumEngine.Runtime.App.Lua3D StratiumEngine.Scripting.Tests StratiumEngine.Runtime.Tests
ctest --test-dir out\build\windows-luajit-dsl --output-on-failure -R '^StratiumEngine\.(Scripting|Runtime)\.Tests$'
```

The dedicated `windows-luajit-dsl` GitHub Actions job uses MSYS2 and a separate build directory; it does not change the standard MSVC/Lua 5.4 matrix. The Runtime test covers both LuaJIT JIT-enabled and interpreter-only execution and verifies PUC Lua is not a DSL fallback. To compile the checked-in fixture manually, run `& .\out\build\windows-luajit-dsl\modules\dsl\stratium-dsl.exe compile modules\dsl\tests\fixtures\valid.dsl out\build\windows-luajit-dsl\valid.generated.lua`; the compiler writes a matching `.dslmap` sidecar. A true 10,000-entity ECS benchmark is deferred until typed query/iteration semantics exist; a numeric-loop proxy is not an equivalent substitute.

`STRATIUM_RECOMPILE_SHADERS=OFF` disables shader compilation even if the Vulkan SDK is installed. The optional `STRATIUM_VULKAN_SDK_ROOT` or `VULKAN_SDK` variables can be used to locate `glslc`.

## Running QC tests

After building a standard Alpha preset, CTest runs the registered runtime-module tests for Assets, Audio, ECS, Input, Core, Physics2D, and Scripting. Editor tests are kept on the separate `editor-dev` branch and are not part of this branch's CTest targets. Core scene tests also cover JSON serialization, legacy scene migration, schema validation, and scene loading:

```powershell
& $cmake --build --preset windows-debug --target test
```

Alternatively, run CTest directly:

```powershell
& "$env:LOCALAPPDATA\Programs\CLion\bin\cmake\win\x64\bin\ctest.exe" `
    --test-dir out\build\windows-debug --output-on-failure
```

Local MinGW/LuaJIT test targets copy their required runtime DLLs next to their executables, so the compiler's DLL directory does not need to be added to the system `PATH`. This deployment note does not apply to the MSVC/Lua 5.4 GitHub Actions jobs.

Audio tests verify WAV/OGG decoding and playback in no-device mode, volume/stop behavior, and malformed OGG errors. Actual audio output on a device requires a separate manual check.

To play a short test tone through the default Windows audio device:

```powershell
& .\out\build\windows-debug\modules\audio\StratiumEngine.Audio.Tests.exe --device-playback
```

Use `windows-release` for runtime Release checks. Editor CPU and Vulkan integration targets belong to the separate `editor-dev` branch and are not configured by `main`.

## Dependency versions

Dependency versions are pinned in the root CMake configuration. The Runtime setup uses SDL3 `release-3.4.20`, GLM `1.0.3`, Jolt Physics `v5.3.0`, Box2D `v2.4.1`, Ogg `v1.3.6`, Vorbis `v1.3.7`, miniaudio `0.11.26`, nlohmann/json `v3.12.0`, cgltf `v1.14`, sol2 `v3.5.0`, Lua `v5.4.8`, and a pinned LuaJIT source revision. Editor-only dependencies are defined on `editor-dev`, not in this branch's CMake configuration.

CMake presets and supported configurations for Linux and macOS are not available yet.
