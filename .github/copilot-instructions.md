# Stratium Engine — GitHub Copilot instructions

Read `AGENTS.md`, `docs/CONTRIBUTING.md`, and `docs/BUILDING.md` before implementation. `AGENTS.md` is the shared repository contract for coding agents.

## Project constraints

- C++20; Windows is the supported development and verification target.
- Four-space indentation, opening braces on new lines, and descriptive names.
- Modules live under `modules/<module>/`: public headers in `include/StratiumEngine/<Module>/`, implementation in `src/`, and tests in `tests/`.
- Declare CMake dependencies explicitly and use `Stratium::<Module>` aliases.
- Preserve API ownership, resource lifetime, and existing error-reporting behavior.
- Do not make structural ECS changes inside `Each` callbacks.
- Inspect existing helpers before adding dependencies or abstractions.
- Update public API, user-facing behavior, or build documentation when affected.
- Do not commit generated output, binaries, secrets, or local game assets.

## Workflow

- Prefer `windows-debug`; use `windows-release` for Release-sensitive changes.
- Build with `cmake --build --preset windows-debug`.
- Run registered tests with `cmake --build --preset windows-debug --target test` or `ctest --test-dir out\build\windows-debug --output-on-failure`.
- Build `StratiumEngine.Editor` for editor changes.
- Build relevant demo targets for example or renderer changes.
- When Vulkan is available, validate `StratiumEngine.Editor.Gltf.GPU.Tests` for graphics/import changes.
- LuaJIT and Lua 5.4 require separate compiler/build-directory configurations.
- Run `git diff --check` before finishing and report commands and unavailable validation.
