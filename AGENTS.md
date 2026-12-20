# Agent instructions

## Repository authority

- Follow `docs/CONTRIBUTING.md` and `docs/BUILDING.md`.
- Keep changes focused, reviewable, and consistent with the existing module architecture.
- Do not invent requirements or replace established project behavior with a generic redesign.

## Project constraints

- Use C++20 and Windows-first CMake/Ninja conventions.
- Do not claim Linux or macOS support.
- Keep modules under `modules/<module>/`:
  - public headers in `include/StratiumEngine/<Module>/`;
  - implementation in `src/`;
  - tests in `tests/`.
- Use `Stratium::<Module>` CMake aliases and declare module dependencies explicitly.
- Use four-space indentation, descriptive names, and opening braces on new lines.
- Preserve public API ownership, resource lifetime, and existing error-reporting conventions.
- Do not silently swallow invalid input or failures.
- Do not make structural ECS changes inside `Each` callbacks; use `DeferredCommands` to
  enqueue mutations and flush them outside iteration.
- Inspect reusable helpers and existing modules before adding dependencies or abstractions.
- Preserve third-party license notices and avoid generated build outputs, binaries, secrets, or local game assets.

## Workflow

1. Read relevant source, tests, and documentation before editing.
2. Make the smallest complete change and update directly affected documentation.
3. Add or update deterministic tests for behavior changed or introduced.
4. Use the standard Windows CMake presets.

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug
cmake --build --preset windows-debug --target test
```

For CTest directly:

```powershell
ctest --test-dir out\build\windows-debug --output-on-failure
```

- Validate `windows-release` for build or behavior changes affecting Release.
- Build `StratiumEngine.Editor` for editor changes.
- Build affected demo targets for renderer or example changes.
- When Vulkan is available, validate `StratiumEngine.Editor.Gltf.GPU.Tests` for graphics/import changes.
- Keep Lua backend changes isolated: LuaJIT requires MinGW and POSIX shell tools, while Lua 5.4 needs a separate build directory/cache.
- Never reuse one CMake build directory across compilers or switch that directory from one toolchain to another.
- Run `git diff --check` before finishing.
- Report exact commands run and validation that could not run.

## Agent behavior

- Inspect before changing: prefer targeted file searches and existing APIs over assumptions.
- Do not revert unrelated or pre-existing work.
- Do not modify source as a proxy for investigation when a direct read or test will answer it.
- Surface uncertainty and environmental limitations; do not report unsupported behavior as verified.
- Keep plans and intermediate notes out of source files unless the user explicitly requests them.
