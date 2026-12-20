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

The Dear ImGui-based editor is included in every CMake configuration; stale `STRATIUM_BUILD_EDITOR=OFF` values in existing CLion profiles will not hide the target. Reload the CMake project and `StratiumEngine.Editor` will appear as a build target and run configuration. To build and run from the command line:

```powershell
& $cmake --preset windows-debug -DCMAKE_MAKE_PROGRAM="$ninja"
& $cmake --build --preset windows-debug --target StratiumEngine.Editor
& .\out\build\windows-debug\modules\editor\StratiumEngine.Editor.exe
```

The editor MVP includes Hierarchy/Inspector, 2D/3D Scene, Content Browser, scene load/save, Play/Pause/Stop, undo/redo, and a Lua console. PNG sprites can be dropped into the 2D viewport and static GLB models into the 3D viewport; see the [Editor preparation notes](EDITOR_PREPARATION.md) for supported features and limitations. To run the real Vulkan-window smoke test:

```powershell
& .\out\build\windows-debug\modules\editor\StratiumEngine.Editor.exe --frames=120
```

The Dear ImGui backend smoke app can be enabled separately:

In the Scene view, use middle-drag to pan in 2D and the wheel to zoom; in 3D, right-drag to orbit and the wheel to zoom.

```powershell
& $cmake --preset windows-debug -DSTRATIUM_BUILD_EDITOR_BACKEND_DEMO=ON -DCMAKE_MAKE_PROGRAM="$ninja"
& $cmake --build --preset windows-debug --target StratiumEngine.Editor.Backend.Demo
& .\out\build\windows-debug\examples\StratiumEngine.Editor.Backend.Demo.exe --frames=120
```

Both applications use Dear ImGui v1.92.5's SDL3 platform and SDL_GPU renderer backends on a real Vulkan render pass.

## Selecting a Lua backend

`STRATIUM_LUA_BACKEND` accepts:

- `AUTO` (default): LuaJIT 2.1 when MinGW, `mingw32-make`, and a POSIX shell are available; otherwise Lua 5.4.8.
- `LUAJIT`: explicitly selects LuaJIT. Currently requires MinGW and a POSIX shell; Git for Windows shell is searched automatically.
- `LUA54`: selects standard Lua 5.4.8.

To select Lua 5.4, add `-DSTRATIUM_LUA_BACKEND=LUA54` to the CMake configure command. The LuaJIT `lua51.dll` must be deployed next to the application executable.

`STRATIUM_RECOMPILE_SHADERS=OFF` disables shader compilation even if the Vulkan SDK is installed. The optional `STRATIUM_VULKAN_SDK_ROOT` or `VULKAN_SDK` variables can be used to locate `glslc`.

## Running QC tests

After building, CTest runs all registered automated test targets. Tests cover Assets, Audio, ECS, Input, Core, Physics2D, Scripting, and the Editor GLB parser/history/viewport math/palette/asset catalog. Core scene tests also cover JSON serialization, legacy scene migration, schema validation, and scene loading:

```powershell
& $cmake --build --preset windows-debug --target test
```

Alternatively, run CTest directly:

```powershell
& "$env:LOCALAPPDATA\Programs\CLion\bin\cmake\win\x64\bin\ctest.exe" `
    --test-dir out\build\windows-debug --output-on-failure
```

MinGW test targets copy required runtime DLLs next to their executables, so the compiler's DLL directory does not need to be added to the system `PATH`.

Audio tests verify WAV/OGG decoding and playback in no-device mode, volume/stop behavior, and malformed OGG errors. Actual audio output on a device requires a separate manual check.

To play a short test tone through the default Windows audio device:

```powershell
& .\out\build\windows-debug\modules\audio\StratiumEngine.Audio.Tests.exe --device-playback
```

CTest Editor targets validate GLB parsing and CPU mesh generation, undo/redo history, viewport ray/hit-test/placement math, sRGB theme color contrast, and deterministic path-based asset catalog metadata/change tracking. A separate Vulkan integration target, not registered with CTest, covers WAV/OGG preview play/stop, GPU GLB upload/rollback, rebinding `BLEND` resources, importing the real `TrafficCone.glb`, scene reopen, alpha-blended frame rendering, frame submission at supported MSAA levels, New/Load Scene save/discard/cancel decisions, and Play/Stop snapshot restoration. Build and run it on a Vulkan-capable machine:

```powershell
& $cmake --build --preset windows-debug --target StratiumEngine.Editor.Gltf.GPU.Tests
& .\out\build\windows-debug\modules\editor\StratiumEngine.Editor.Gltf.GPU.Tests.exe
```

Replace `windows-debug` with `windows-release` for Release. Dialog decisions and Play/Stop engine transitions are automated; real mouse/keyboard UI workflows still require separate manual verification.

## Dependency versions

Dependency versions are pinned in the root CMake configuration. The current setup uses SDL3 `release-3.4.20`, GLM `1.0.3`, Jolt Physics `v5.3.0`, Box2D `v2.4.1`, Ogg `v1.3.6`, Vorbis `v1.3.7`, miniaudio `0.11.26`, nlohmann/json `v3.12.0`, toml++ `v3.4.0`, sol2 `v3.5.0`, Lua `v5.4.8`, and a pinned LuaJIT source revision.

CMake presets and supported configurations for Linux and macOS are not available yet.
