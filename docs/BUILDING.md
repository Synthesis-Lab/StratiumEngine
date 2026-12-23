# Building and testing

**Language:** English · [Türkçe](tr/BUILDING.md)

This guide covers the tools and commands needed to configure, build, and test Stratium Engine on Windows.

## Requirements

- Windows
- CMake 3.21 or newer (the CMake bundled with CLion is supported)
- Clang-cl (the Windows Clang frontend); Visual Studio C++ Build Tools provide the Windows SDK and linker/runtime libraries, not the C/C++ compiler
- Ninja
- Internet access on the first configure to fetch dependencies
- The checked-in LuaJIT CMake integration still uses a MinGW-specific build path, but MinGW has been dropped from the project toolchain policy. There is not yet a supported Clang-based LuaJIT/DSL build path in this repository.

SDL3, GLM, Jolt Physics, Box2D, miniaudio, sol2, and the selected Lua runtime are fetched at pinned revisions by CMake. SDL3 and GLM do not need to be installed separately.

## Compiler policy and GitHub Actions toolchain

The Engine and DSL use only Clang-family compilers: Clang-cl on Windows, Clang on Linux, and Apple Clang on macOS; DSL toolchain targets also include Apple Clang on iOS and Android NDK Clang on Android. MSVC and GCC are not used. Linux/macOS/Android/iOS toolchain choices do not mean this Windows-focused branch supports those platforms. The current DSL compiler target inherits the configured Engine CMake compiler, and the LuaJIT build integration remains MinGW-specific, so the adopted Clang-based DSL/LuaJIT path is not yet implemented or validated.

The `windows-debug` and `windows-release` GitHub Actions jobs install LLVM/Clang 19.1 and initialize the Visual Studio environment for the Windows SDK and linker/runtime libraries. The CMake presets select `clang-cl` for C and C++; CI validates Clang-cl with Lua 5.4. This does not change the locally selectable Lua backends described below.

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
& .\out\build\clang-cl\windows-debug\modules\runtime\StratiumEngine.Runtime.exe --frames=120
& .\out\build\clang-cl\windows-debug\modules\runtime\StratiumEngine.Runtime.Lua3D.exe --frames=120
```

## Vulkan demos

The 2D renderer, 2D physics, perspective 3D renderer, and 3D physics examples are built by default. All open real SDL_GPU Vulkan windows:

```powershell
& $cmake --build --preset windows-debug --target StratiumEngine.2D.Renderer.Demo StratiumEngine.2D.Demo StratiumEngine.3D.Demo StratiumEngine.3D.Physics.Demo
& .\out\build\clang-cl\windows-debug\examples\StratiumEngine.2D.Renderer.Demo.exe
& .\out\build\clang-cl\windows-debug\examples\StratiumEngine.2D.Demo.exe
& .\out\build\clang-cl\windows-debug\examples\StratiumEngine.3D.Demo.exe
& .\out\build\clang-cl\windows-debug\examples\StratiumEngine.3D.Physics.Demo.exe
```

The 2D renderer example demonstrates alpha-blended colored shapes, Transform matrices, and draw ordering. The 2D physics example draws a Box2D-driven box; the 3D renderer example draws a perspective rotating cube and an ECS `MeshRender` triangle. The 3D physics example simulates boxes and a sphere colliding with a static floor using Jolt, then renders their ECS Transforms. Pass a frame limit for an automated smoke run; the 3D physics example also verifies physics advancement and Transform synchronization:

```powershell
& .\out\build\clang-cl\windows-debug\examples\StratiumEngine.2D.Renderer.Demo.exe --frames=120
& .\out\build\clang-cl\windows-debug\examples\StratiumEngine.2D.Demo.exe --frames=120
& .\out\build\clang-cl\windows-debug\examples\StratiumEngine.3D.Demo.exe --frames=120
& .\out\build\clang-cl\windows-debug\examples\StratiumEngine.3D.Physics.Demo.exe --frames=120
```

To omit examples from the build, configure CMake with `-DSTRATIUM_BUILD_EXAMPLES=OFF`.

The Editor source and build targets are kept on the `editor-dev` branch and are frozen until Beta. They are intentionally absent from this branch; see the [Editor preparation notes](EDITOR_PREPARATION.md) for the architecture and historical feature overview.

## Selecting a Lua backend

`STRATIUM_LUA_BACKEND` accepts:

- `AUTO` (default): the current implementation selects LuaJIT 2.1 when MinGW, `mingw32-make`, and a POSIX shell are available; otherwise it selects Lua 5.4.8. MinGW is no longer an approved project toolchain, so this legacy auto-selection is not a supported DSL configuration.
- `LUAJIT`: explicitly selects LuaJIT. The current implementation requires MinGW and a POSIX shell, which conflicts with the adopted Clang-based DSL policy; there is not yet a supported Clang-based LuaJIT/DSL build. Use `LUA54` for the supported Windows Engine workflow.
- `LUA54`: selects standard Lua 5.4.8.

To select Lua 5.4, add `-DSTRATIUM_LUA_BACKEND=LUA54` to the CMake configure command. The LuaJIT `lua51.dll` must be deployed next to the application executable.

`STRATIUM_RECOMPILE_SHADERS=OFF` disables shader compilation even if the Vulkan SDK is installed. The optional `STRATIUM_VULKAN_SDK_ROOT` or `VULKAN_SDK` variables can be used to locate `glslc`.

## Running QC tests

After building a standard Alpha preset, CTest runs the registered runtime-module tests for Assets, Audio, ECS, Input, Core, Physics2D, and Scripting. Editor tests are kept on the separate `editor-dev` branch and are not part of this branch's CTest targets. Core scene tests also cover JSON serialization, legacy scene migration, schema validation, and scene loading:

```powershell
& $cmake --build --preset windows-debug --target test
```

Alternatively, run CTest directly:

```powershell
& "$env:LOCALAPPDATA\Programs\CLion\bin\cmake\win\x64\bin\ctest.exe" `
    --test-dir out\build\clang-cl\windows-debug --output-on-failure
```

Audio tests verify WAV/OGG decoding and playback in no-device mode, volume/stop behavior, and malformed OGG errors. Actual audio output on a device requires a separate manual check.

To play a short test tone through the default Windows audio device:

```powershell
& .\out\build\clang-cl\windows-debug\modules\audio\StratiumEngine.Audio.Tests.exe --device-playback
```

Use `windows-release` for runtime Release checks. Editor CPU and Vulkan integration targets belong to the separate `editor-dev` branch and are not configured by `main`.

## Dependency versions

Dependency versions are pinned in the root CMake configuration. The Runtime setup uses SDL3 `release-3.4.20`, GLM `1.0.3`, Jolt Physics `v5.3.0`, Box2D `v2.4.1`, Ogg `v1.3.6`, Vorbis `v1.3.7`, miniaudio `0.11.26`, nlohmann/json `v3.12.0`, cgltf `v1.14`, sol2 `v3.5.0`, Lua `v5.4.8`, and a pinned LuaJIT source revision. Editor-only dependencies are defined on `editor-dev`, not in this branch's CMake configuration.

CMake presets and supported configurations for Linux and macOS are not available yet.
