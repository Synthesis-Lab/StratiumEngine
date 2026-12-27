# Contributing and collaboration guide

**Language:** English · [Türkçe](tr/CONTRIBUTING.md)

Stratium Engine is open source and welcomes contributions. This guide describes the project scope, technical standards, and collaboration workflow for bug reports, ideas, and code changes.

## Project scope and requirements

- The project is developed in C++20.
- Windows is currently the official development and validation target. Linux/macOS support should not be considered complete.
- The Engine and DSL use only Clang-family compilers: Clang-cl on Windows, Clang on Linux, and Apple Clang on macOS; DSL toolchain targets also include Apple Clang on iOS and Android NDK Clang on Android. MSVC and GCC are not used. These compiler choices do not imply support on platforms that are not currently supported; the DSL compiler inherits the Engine's selected Clang compiler, while the LuaJIT build integration remains MinGW-specific and the complete DSL/LuaJIT workflow has not yet been validated.
- Use CLion CMake profiles, or CMake 3.21+ with Ninja.
- Manage external dependencies through pinned revisions/tags with CMake FetchContent where practical.
- The current technology choices are SDL3/SDL_GPU for graphics and input, Jolt for 3D physics, miniaudio for audio, and Lua through the Lua C API.
- Respect the MIT license of this project and the license terms of its dependencies.
- Consoles/Web, DirectX, and Metal are not current project targets.

## Code and architecture standards

- Keep modules under `modules/<module>/`; place public headers in `include/StratiumEngine/<Module>/`, implementation in `src/`, and related tests in `tests/`.
- Define new module CMake aliases in the `Stratium::<Module>` namespace and declare dependencies explicitly.
- Follow the existing style: four-space indentation, opening braces on a new line, and descriptive names.
- Preserve ownership and lifecycle rules in public APIs. State clearly who owns each resource handle and how it is released.
- Do not silently swallow errors. Use the module's existing error-reporting approach and return explicit failures for invalid input.
- Do not perform structural changes inside ECS `Each` callbacks. `DeferredCommands` queues copyable commands that receive `Registry&`. `Flush` fails during Registry iteration or reentrant calls and executes only commands pending when that flush begins; commands added during a flush wait for the next one, and empty commands are rejected.
- Inspect existing modules and reusable helpers before adding dependencies or generic abstractions.
- Avoid unnecessary comments, unrelated refactors, and behavior changes outside the scope of the contribution.

## Contribution workflow

1. For a bug or feature, open an issue describing expected behavior, reproduction steps, and relevant configuration. Small, well-scoped changes may go directly to a pull request.
2. Keep each change focused; update documentation when module APIs or user-visible behavior change.
3. Add or update relevant tests. Prefer deterministic tests for logic that does not depend on a platform.
4. In the pull request description, explain what changed, why it is needed, and which commands were used to validate it.
5. Keep changes reviewable and address review feedback with technical reasoning.

## Build and validation

Follow [Building and testing](BUILDING.md) first. To build and run Windows Debug tests:

```powershell
cmake --build --preset windows-debug
cmake --build --preset windows-debug --target test
```

Also validate the `windows-release` preset when the change affects Release builds or behavior. For Lua/CMake backend changes, test both LuaJIT and Lua 5.4 where possible. Clearly report validation that could not be performed due to local environment limitations.

Before submitting, run `git diff --check` and review the scope of the change. The project does not currently require a separate automated formatter or linter; follow the existing file style.

## Communication and conduct

- Keep technical discussions respectful, constructive, and focused.
- When reporting an issue, include the OS, compiler, CMake preset, and relevant output where possible. Do not share personal paths, tokens, or other sensitive information.
- Discuss the scope of large design changes in an issue or discussion before implementation.
- Contributions must comply with this project's MIT license and preserve third-party license terms.
