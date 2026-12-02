# Building and testing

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

## Vulkan rendering demos

The 2D physics and perspective 3D renderer examples are built by default. Both open real SDL_GPU Vulkan windows:

```powershell
& $cmake --build --preset windows-debug --target StratiumEngine.2D.Demo StratiumEngine.3D.Demo
& .\out\build\windows-debug\examples\StratiumEngine.2D.Demo.exe
& .\out\build\windows-debug\examples\StratiumEngine.3D.Demo.exe
```

The 2D example draws a Box2D-driven box; the 3D example draws a perspective rotating cube and an ECS `MeshRender` triangle. Pass a frame limit for an automated smoke run:

```powershell
& .\out\build\windows-debug\examples\StratiumEngine.2D.Demo.exe --frames=120
& .\out\build\windows-debug\examples\StratiumEngine.3D.Demo.exe --frames=120
```

To omit examples from the build, configure CMake with `-DSTRATIUM_BUILD_EXAMPLES=OFF`.

## Selecting a Lua backend

`STRATIUM_LUA_BACKEND` accepts:

- `AUTO` (default): LuaJIT 2.1 when MinGW, `mingw32-make`, and a POSIX shell are available; otherwise Lua 5.4.8.
- `LUAJIT`: explicitly selects LuaJIT. Currently requires MinGW and a POSIX shell; Git for Windows shell is searched automatically.
- `LUA54`: selects standard Lua 5.4.8.

To select Lua 5.4, add `-DSTRATIUM_LUA_BACKEND=LUA54` to the CMake configure command. The LuaJIT `lua51.dll` must be deployed next to the application executable.

`STRATIUM_RECOMPILE_SHADERS=OFF` disables shader compilation even if the Vulkan SDK is installed. The optional `STRATIUM_VULKAN_SDK_ROOT` or `VULKAN_SDK` variables can be used to locate `glslc`.

## Running tests

After building, run CTest:

```powershell
& $cmake --build --preset windows-debug --target test
```

Alternatively, run CTest directly:

```powershell
& "$env:LOCALAPPDATA\Programs\CLion\bin\cmake\win\x64\bin\ctest.exe" `
    --test-dir out\build\windows-debug --output-on-failure
```

MinGW test targets copy required runtime DLLs next to their executables, so the compiler's DLL directory does not need to be added to the system `PATH`.

## Dependency versions

Dependency versions are pinned in the root CMake configuration. The current setup uses SDL3 `release-3.4.20`, GLM `1.0.3`, Jolt Physics `v5.3.0`, Box2D `v2.4.1`, miniaudio `0.11.26`, sol2 `v3.5.0`, Lua `v5.4.8`, and a pinned LuaJIT source revision.

CMake presets and supported configurations for Linux and macOS are not available yet.
