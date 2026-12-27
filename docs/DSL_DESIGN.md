# Dubsar gameplay DSL design brief (Stratium Engine)

**Language:** English · [Türkçe](tr/DSL_DESIGN.md)

**Status:** The language is named **Dubsar** (`.dbs`). The existing v1 CPU compiler/type checker (currently `.dsl`), Lua 5.1 source generation, and narrow LuaJIT Runtime slice are implemented and validated locally with Clang-cl + LuaJIT 2.1 in both `windows-debug` and `windows-release` (25/25 CTest including JIT and interpreter DSL Runtime tests). `.github/workflows/windows.yml` is configured with `STRATIUM_LUA_BACKEND=LUAJIT` (remote CI run not yet verified). The Dubsar decisions recorded below (`f32` default float literal, compile-time `import stratium` / `import stratium.<module>`, sandboxed execution with hidden compiler-emitted LuaJIT FFI, and phased `sol2` exit via C ABI + Lua C API) are approved design decisions not yet implemented in code. This does not claim general non-Windows platform support or completion of ECS query/component APIs. Alpha and Beta continue to use the existing Lua Runtime/Framework as their primary workflow.

## Product intent

The language (**Dubsar**, file extension `.dbs`) is for authoring game logic in Stratium Engine, with strategy and real-time strategy (RTS) workloads as its primary optimization target. It is not intended to be a general-purpose replacement for C++ or Lua. The language should make ECS systems and data-oriented gameplay code natural to express, while the Runtime continues to expose engine functionality through an explicit capability API.

Dubsar uses static typing with local initializer-based type inference (`let`/`var`) to avoid annotation clutter without introducing dynamic typing. Luau, C#, GDScript, and Verse are syntax and ergonomics references only; no syntax compatibility or implementation reuse is promised, and Verse speculative backtracking/failable-expression semantics are out of scope.

## First-version language contract

The compiler accepts top-level function and component declarations, typed function signatures and component fields, local declarations, assignments, calls, conditionals, loops, and returns. Its initial grammar is:

```text
program          ::= { component_decl | function_decl }
component_decl   ::= "component" IDENT "{" { field_decl } "}"
field_decl       ::= IDENT ":" type ";"
function_decl    ::= "fn" IDENT "(" [parameters] ")" "->" type block
parameters       ::= parameter { "," parameter }
parameter        ::= IDENT ":" type
type             ::= "bool" | "i32" | "u32" | "f32" | "f64" | "string"
                   | "Entity" | "Vec2" | "Vec3" | "Vec4" | "Quat" | "void"
block            ::= "{" { statement } "}"
statement        ::= local_decl ";" | assignment ";" | expression ";"
                   | "return" [expression] ";" | if_stmt | while_stmt
local_decl       ::= ("let" | "var") IDENT [":" type] "=" expression
assignment       ::= lvalue "=" expression
if_stmt          ::= "if" expression block ["else" block]
while_stmt       ::= "while" expression block
```

Expressions in this slice are literals, local names, vector/quaternion value fields, statically resolved function calls, parentheses, unary `!`/`-`, arithmetic `+ - * / %`, comparisons, equality, boolean `&&`/`||`, and explicit numeric `as` casts. Functions are statically called; the first slice has no function values, closures, varargs, generics, user-defined operator overloads, dynamic dispatch, tables/maps, reflection, macros, or async constructs. Component declarations define typed schemas, but runtime construction/access of those declared components is outside this compiler-front-end slice. Component fields must use a non-`void` type from the table above; names are unique within each declaration.

Every function parameter, return type, and component field has an explicit type. Both `let` (immutable) and `var` (mutable) locals require an initializer. A local may omit its annotation only when that initializer has one statically known type; the inferred type is fixed for the local's lifetime. There is no `any`, untyped `nil`, implicit dynamic conversion, or inference for public function/component interfaces. A numeric literal may take the explicitly expected type when it is representable; otherwise an uncontextualized integer literal defaults to `i32` and a decimal/exponent literal defaults to `f32` in the Dubsar contract (note: the existing v1 compiler still defaults uncontextualized float literals to `f64` until updated).

## Module imports (`Dubsar` contract — planned)

Dubsar replaces runtime `require` with compile-time `import`:

- `import stratium` binds the root engine namespace so calls remain qualified (e.g., `stratium.input.is_key_down(...)`).
- `import stratium.input` binds the selected submodule directly (e.g., `input.is_key_down(...)`).
- User-module imports resolve deterministically within the project root without circular dependencies or dynamic runtime loading.
- Importing an engine module never bypasses host capability approval.

The v1 value types are `bool`, `i32`, `u32`, `f32`, `f64`, UTF-8 `string`, opaque `Entity`, and value types `Vec2`, `Vec3`, `Vec4`, and `Quat`. `i64`, `u64`, `char`, and dynamic collections are excluded from this slice; 64-bit integer representation and storage semantics must be designed separately rather than silently relying on LuaJIT's number representation.

Numeric operations require operands of the same type. Integer arithmetic is checked: overflow, unsigned underflow, division/remainder by zero, and signed minimum divided by `-1` produce a source-mapped runtime error rather than wrapping. Integer division truncates toward zero. Numeric conversion requires an explicit `as` cast: integer-to-integer narrowing is range-checked; float-to-integer requires a finite, integral, in-range value; integer/float conversion is explicit, with `f32` rounding to IEEE-754 binary32 and `f64` using binary64. `f32` operations round to binary32; float operations otherwise follow IEEE-754. Engine capabilities validate values such as transforms when their APIs require finite inputs.

Strings are immutable UTF-8 values owned by the DSL VM. Passing a string to a host capability copies or consumes it for that call; a C++ binding must not retain a pointer into Lua-managed string storage. Entity and vector values are opaque/value-semantic API types, not native pointers. These rules apply regardless of the LuaJIT garbage collector and do not expose FFI.

The standalone `stratium-dsl` compiler type-checks `.dsl` source before emitting Lua 5.1-compatible source and a deterministic `.dslmap` sidecar. Each generated Lua source span maps back to the original DSL file, line, and column; compiler and Runtime diagnostics report original source locations. The current v1 grammar has no import declarations and compiles one source file at a time; generated programs do not use runtime `require` or arbitrary module loading.

## Compiler frontend CLI

The CPU CLI provides `stratium-dsl check <source.dsl>` to lex, parse, and type-check source with stable file/line/column diagnostics, and `stratium-dsl compile <source.dsl> [output.lua]` to emit readable Lua 5.1-compatible source plus a deterministic `.dslmap` sidecar. When `output.lua` is omitted, the compiler replaces the input extension with `.lua` and `.dslmap` respectively.

## Execution and Runtime boundary

The first compiler-to-Runtime vertical slice is implemented: the standalone CLI emits readable Lua 5.1 source and source mapping, and `.dsl` projects execute only on LuaJIT 2.1. LuaJIT's JIT is used when enabled; the same VM runs its interpreter when JIT is disabled or unavailable. Runtime tests exercise both modes. PUC Lua 5.4 is never a DSL backend or fallback.

This DSL path does not change the existing Lua Framework backend configuration, which continues to support LuaJIT and Lua 5.4; existing Lua projects remain on that path.

## C++ / LuaJIT boundary and phased `sol2` exit

Host-to-Dubsar lifecycle entry points (`init`, `update`, `draw`, `quit`) are called through the **Lua C API** (avoiding fragile FFI-to-Lua reentrant callbacks). Hot Dubsar-to-Engine capability calls (math, entity, input, transform, and future ECS batch/query operations) execute through **LuaJIT FFI** against a flat `extern "C"` ABI emitted only inside closed compiler-generated wrapper code.

Dubsar runs in a restricted capability sandbox: user `.dbs` code **cannot** access `ffi`, `jit`, `io`, `os`, `debug`, `package`, `require`, `dofile`, `loadfile`, dynamic `load`/`loadstring`, raw pointers, arbitrary shared libraries, or OS APIs. All C ABI boundaries forbid C++ exceptions escaping across C linkage and copy UTF-8 strings (`const char* ptr, uint32_t len`) instead of retaining Lua GC pointers.

Transition away from `sol2` is phased:
1. Build the `sol2`-free Dubsar C ABI + LuaJIT FFI vertical slice (lifecycle via Lua C API, plus `runtime`, `math`, `entity`, `input`, and `transform` capabilities).
2. Migrate the existing Lua Framework bindings (`Assets`, `Audio`, `Graphics`, `Physics`, `System`, `World`) module by module to a thin C++20 Lua C API wrapper layer.
3. Remove the `sol2` FetchContent dependency once all modules and tests pass without it.

*Current implementation note:* Existing bindings in `modules/scripting` still use `sol2` until this phased migration executes.

`RuntimeHost` selects Lua or DSL through a narrow application-backend boundary; both currently use the owned `ScriptEngine`, while Core remains independent of scripting implementations. The DSL compiler is not embedded into Core or the existing Lua Framework backend.

```mermaid
graph LR
Host[Runtime Host] --> Contract[Backend Contract]
Contract --> Lua[Existing Lua Backend]
Contract --> DSL[DSL Backend]
DSL --> Compiler[Standalone DSL Compiler]
Compiler --> Target[Generated Lua 5.1 And Source Map]
Target --> LuaJIT[LuaJIT 2.1 JIT Or Interpreter]
Lua --> API[Engine Capability API]
LuaJIT --> API
API --> Modules[Approved Engine Modules]
```

## ECS and strategy/RTS workload goals

- Prefer typed component data, systems, and query/batch operations over per-entity script callbacks that repeatedly cross a VM/native boundary.
- Keep hot, large-scale simulation work measurable against equivalent C++ ECS workloads; JIT availability alone is not evidence that an RTS workload meets its frame-time target.
- Structural ECS changes during iteration should use a deferred command path and be applied outside the iteration, consistent with the engine's existing ECS mutation rules.
- The language may expose engine-specific math and entity types, but the exact query syntax, scheduling model, access rules, and parallel execution semantics are open design decisions.

The planned performance protocol remains Windows Release, CPU-only, 10,000 entities, 1,000 frames, three runs, and median/p95 script time and allocations compared with equivalent C++ ECS work. This benchmark is explicitly deferred until the DSL has typed ECS query/iteration semantics: the current slice has no collections, component runtime access, or entity queries, so it cannot express the target workload. Do not substitute a numeric-loop proxy or report performance claims. Once the API exists, record hardware, compiler, backend, and workload details without GPU time, and define an additional GC-pause threshold before using it as a pass/fail criterion.

## Memory management and garbage collection

An ECS/RTS-optimized custom garbage collector is a long-term design aspiration, not a first-prototype requirement. Begin evaluation with LuaJIT's existing collector and measure allocation rate, peak script heap, GC pause distribution, and frame-time impact under representative workloads. A custom collector, LuaJIT fork, or alternative runtime should be considered only if reproducible measurements show that the baseline misses agreed requirements and simpler allocation/API changes are insufficient.

Because LuaJIT's collector is integrated with its VM, replacing it is a separate high-cost architecture decision; passing a custom allocator to LuaJIT would not by itself replace its collector. No custom GC behavior or performance result is claimed here.

## Capability boundary and threat model

The currently implemented DSL Engine capability allowlist is intentionally narrower than the existing Lua Framework API and is granted per operation, not by forwarding whole Lua tables:

- Runtime lifecycle callbacks `init`, `update(dt)`, `draw`, and `quit`, plus an explicit `runtime.quit` request.
- Pure typed math constructors and operations for scalar/vector/quaternion values.
- Entity creation/destruction/liveness.
- Read-only keyboard down/pressed queries.
- Transform position get/set and translation operations.

Typed math constructors/operations and Runtime lifecycle callbacks are also implemented. Runtime and compiler tests reject unapproved facilities. Scene/camera/light, component access, entity query/iteration, assets, graphics, audio, physics, and filesystem capabilities remain future work; an existing Lua module does not automatically grant its functions to DSL code. The Runtime environment omits `io`, `os`, `debug`, `package`, `require`, `dofile`, `loadfile`, dynamic `load`/`loadstring`, LuaJIT `ffi`/`jit`, and arbitrary filesystem/module access.

This is an API capability boundary for trusted project game code, not OS-level isolation. It does not promise safety against malicious or compromised projects, untrusted mods, or native-code vulnerabilities in the engine or LuaJIT. Strong isolation for untrusted content would require a separately scoped process/OS security design.

## LuaJIT support and validation matrix

LuaJIT upstream documents Windows x86, x64, and ARM64, and multiple POSIX operating systems/architectures; LuaJIT's v2.1 JIT support is architecture-dependent. These upstream statements are not Stratium platform promises. The upstream [status matrix](https://luajit.org/status.html), [build instructions](https://luajit.org/install.html), and [runtime options](https://luajit.org/running.html) are the reference sources; `-joff` runs the LuaJIT interpreter without the JIT compiler.

The Engine and DSL compiler use only Clang-family toolchains: Clang-cl on Windows, Clang on Linux, and Apple Clang on macOS; DSL targets also include Apple Clang on iOS and Android NDK Clang on Android. MSVC and GCC are not used. These compiler decisions do not imply that the current branch supports those platforms. On Windows, both the DSL compiler target and the LuaJIT 2.1 CMake build use the configured `clang-cl` toolchain.

| Target/configuration | Upstream/runtime fact | Stratium status |
| --- | --- | --- |
| Windows x64, MinGW (legacy) | LuaJIT 2.1 has an upstream build path; the old repository path required MinGW, `mingw32-make`, and POSIX shell tools. | Replaced by the CMake `clang-cl` build; preset and CI job removed, and MinGW is no longer an approved toolchain. |
| Windows x64, Clang-cl | LuaJIT 2.1 builds directly through CMake using `minilua`, `dynasm`, `buildvm`, and `clang-cl` to emit `lua51.dll` and `lua51.lib`. | Validated locally in both `windows-debug` and `windows-release` (Clang 22.1.3, 25/25 CTest including JIT and interpreter DSL Runtime tests). `.github/workflows/windows.yml` is configured with `STRATIUM_LUA_BACKEND=LUAJIT` (remote CI run not yet verified). |
| macOS/iOS, Linux, Android | Upstream/runtime support varies by platform and architecture. | DSL compiler toolchain intent is Apple Clang, Clang, and Android NDK Clang respectively; no matching Stratium build configuration or validation is established. |
| LuaJIT interpreter-only | LuaJIT can disable JIT and continue interpreting Lua 5.1 code. | Exercised in `StratiumEngine.Runtime.Tests` under both `windows-debug` and `windows-release` Clang-cl + LuaJIT builds. |

Standard Windows CI is configured to validate the Engine and DSL with Clang-cl + LuaJIT 2.1 (`STRATIUM_LUA_BACKEND=LUAJIT`); locally, both `windows-debug` and `windows-release` passed 25/25 CTest with Clang-cl + LuaJIT 2.1. If LuaJIT is unavailable, DSL startup fails clearly and never selects PUC Lua.

## Remaining DSL gates

- Implement the approved Dubsar compiler updates: `.dbs` extension, `f32` default uncontextualized float literals, compile-time `import stratium` / `import stratium.<module>`, and `TypeTable`/`TypeId` support for richer local inference.
- Implement the phased `sol2` exit: first the `sol2`-free Dubsar C ABI + hidden LuaJIT FFI vertical slice, then module-by-module Lua C API migration of existing Framework bindings.
- Typed ECS query/iteration syntax and component runtime access; the 10,000-entity/1,000-frame performance baseline is blocked on this design.
- Remaining Engine capability signatures and versioning, including planned scene, asset, graphics, audio, and physics APIs.
- Verify the updated Clang-cl + `LUAJIT` GitHub Actions workflow on a remote run, and define supported non-Windows platform configurations before claiming support beyond Windows.
- Quantitative GC pause, heap, and allocation budgets, to be set from representative measurements before deciding whether LuaJIT's collector is insufficient.

## Scope of this brief

This document defines the selected v1 design contract and records the implemented compiler and narrow DSL Runtime slice. The Windows Clang-cl LuaJIT build integration is now implemented and validated locally in Debug and Release (25/25 CTest), and `.github/workflows/windows.yml` is configured for Clang-cl + `LUAJIT` (remote CI run pending). Non-Windows support and ECS query semantics/performance measurement remain deferred. The DSL path does not change the existing Lua Framework backend or authorize Editor work. Remaining gates are tracked in the [roadmap](ROADMAP.md).