# Stratium Engine — Junie guidelines

Read `AGENTS.md`, `docs/CONTRIBUTING.md`, and `docs/BUILDING.md` before implementation. `AGENTS.md` is the shared repository contract for coding agents.

## Project and code conventions

- C++20; Windows is the supported development and verification target.
- Use four-space indentation, opening braces on new lines, and descriptive names.
- Keep modules under `modules/<module>/`, with public headers in `include/StratiumEngine/<Module>/`, implementation in `src/`, and tests in `tests/`.
- Declare dependencies explicitly and use `Stratium::<Module>` CMake aliases.
- Preserve API ownership and resource lifetime; use existing error-reporting conventions.
- Never make structural ECS changes inside `Each`; use the existing `DeferredCommands` queue for deferred work. `Flush` must run outside Registry iteration, rejects reentrant calls, and leaves commands queued during a flush for the next flush.
- Inspect existing helpers before adding dependencies or abstractions.
- Update directly affected documentation and preserve third-party licenses.

## Workflow and verification

- Prefer `windows-debug`; use `windows-release` for Release-sensitive changes.
- Build with `cmake --build --preset windows-debug`.
- Run registered tests with `cmake --build --preset windows-debug --target test` or `ctest --test-dir out\build\windows-debug --output-on-failure`.
- Build `StratiumEngine.Editor` for editor changes and relevant demo targets for affected examples.
- Build and run `StratiumEngine.Editor.Gltf.GPU.Tests` for graphics/import changes when Vulkan is available.
- LuaJIT requires MinGW and POSIX shell tools; keep LuaJIT and Lua 5.4 in separate build directories.
- Run `git diff --check`, report exact commands, and state unavailable validation.
