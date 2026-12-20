# Shared repository agent instructions

This file is the canonical engineering contract for all coding agents. Read it together with `docs/CONTRIBUTING.md` and `docs/BUILDING.md` before implementation. Provider-specific files are compatibility entry points and must link here instead of duplicating these rules.

## Project constraints

- Use C++20 and Windows-first CMake/Ninja conventions. Windows is the official development and validation target; do not claim Linux or macOS support.
- Keep modules under `modules/<module>/`: public headers in `include/StratiumEngine/<Module>/`, implementation in `src/`, and tests in `tests/`.
- Use `Stratium::<Module>` CMake aliases and declare module dependencies explicitly.
- Use four-space indentation, descriptive names, and opening braces on new lines.
- Preserve public API ownership, resource lifetime, and existing error-reporting conventions. Do not silently swallow invalid input or failures.
- Do not make structural ECS changes inside `Each` callbacks; enqueue them with `DeferredCommands` and flush outside iteration.
- Inspect reusable helpers and existing modules before adding dependencies or abstractions.
- Preserve third-party license notices. Do not commit generated outputs, binaries, secrets, machine-specific paths, or local game assets.
- The Editor is frozen until Beta. Its opt-in maintenance preset is regression-only and does not authorize Editor source, feature, or bug-fix changes.

## Workflow

1. Read relevant source, tests, and documentation before editing; keep changes focused and reviewable.
2. Make the smallest complete change, update directly affected documentation, and add deterministic tests for changed behavior.
3. Prefer the standard `windows-debug` preset. Validate `windows-release` for changes affecting Release builds or behavior.
4. Build affected demos for renderer/example changes. When Vulkan is available, run the relevant GPU integration target; keep GPU validation separate from CPU CTest claims.
5. Keep Lua backend configurations isolated: LuaJIT requires MinGW and POSIX shell tools, while Lua 5.4 needs a separate build directory/cache. Never reuse a build directory across compilers or toolchains.
6. Run `git diff --check` before finishing. Report exact commands and any validation that could not run.

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug
cmake --build --preset windows-debug --target test
```

For CTest directly:

```powershell
ctest --test-dir out\build\windows-debug --output-on-failure
```
