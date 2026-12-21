# Stratium gameplay DSL design brief

**Language:** English · [Türkçe](tr/DSL_DESIGN.md)

**Status:** Design proposal only. No DSL syntax, compiler, runtime backend, or custom garbage collector is implemented. Alpha and Beta continue to use the existing Lua Runtime/Framework.

## Product intent

The proposed language is for authoring game logic in Stratium Engine, with strategy and real-time strategy (RTS) workloads as its primary optimization target. It is not intended to be a general-purpose replacement for C++ or Lua. The language should make ECS systems and data-oriented gameplay code natural to express, while the Runtime continues to expose engine functionality through an explicit capability API.

The language is intended to have mandatory static type declarations and a modern syntax informed by Luau's design. This is inspiration, not a promise of Luau syntax, compatibility, or implementation reuse. Exact grammar, type rules, and error behavior remain design work.

## Proposed type system

Every variable, function parameter and return value, and declared component field should have an explicit type. A future type checker should reject type errors before game code runs; runtime checks remain necessary at engine/API boundaries. Exact conversion, inference, and generic rules are open decisions.

The following are candidate types, not a finalized language ABI:

| Category | Candidate types | Open questions |
| --- | --- | --- |
| Integers | `i8`, `u8`, `i16`, `u16`, `i32`, `u32`, `i64`, `u64` | Whether familiar aliases such as `int` are provided; overflow and integer-division rules |
| Floating point | `f32`, `f64` | Whether `float`/`double` are aliases; conversion and determinism requirements |
| Scalar values | `bool`, `char`, `string` | Character encoding and width; string encoding and ownership |
| Engine values | `vec2`, `vec3`, `vec4`, `quat`, `Entity` | Canonical names, serialization, and which ECS component types are script-visible |

The language must not collapse numeric values into one dynamically typed `number` type. Fixed-width candidates are intended to make storage and API boundaries explicit; they still require specified overflow, conversion, and serialization behavior before implementation.

## Execution and Runtime boundary

The DSL's execution substrate is LuaJIT 2.1, targeting a deliberately constrained Lua 5.1-compatible form. The target behavior is LuaJIT JIT execution on supported platforms and LuaJIT's interpreter where JIT is unavailable or disabled. PUC Lua is not a fallback for DSL projects. The exact platform support matrix and LuaJIT deployment details must be validated before a prototype is accepted.

This requirement applies only to the future DSL. It does not change the existing Lua Framework backend configuration, which currently supports LuaJIT and Lua 5.4; existing Lua projects remain on that path unless a separate decision changes it.

The previously selected Runtime architecture remains a language-neutral backend contract: Runtime selects a backend, Core remains independent of scripting implementations, and both language backends use an explicit Engine Capability API. A first compiler experiment may type-check DSL source and lower a small subset to LuaJIT-accepted code. That is a prototype option, not a final commitment to source transpilation or a replacement for the shared backend boundary.

```mermaid
graph LR
Host[Runtime Host] --> Contract[Backend Contract]
Contract --> Lua[Existing Lua Backend]
Contract --> DSL[Future DSL Backend]
DSL --> Frontend[Parser And Type Checker]
Frontend --> Target[Restricted LuaJIT Target]
Target --> LuaJIT[LuaJIT 2.1]
Lua --> API[Engine Capability API]
LuaJIT --> API
API --> Modules[Approved Engine Modules]
```

## ECS and strategy/RTS workload goals

- Prefer typed component data, systems, and query/batch operations over per-entity script callbacks that repeatedly cross a VM/native boundary.
- Keep hot, large-scale simulation work measurable against equivalent C++ ECS workloads; JIT availability alone is not evidence that an RTS workload meets its frame-time target.
- Structural ECS changes during iteration should use a deferred command path and be applied outside the iteration, consistent with the engine's existing ECS mutation rules.
- The language may expose engine-specific math and entity types, but the exact query syntax, scheduling model, access rules, and parallel execution semantics are open design decisions.

The initial performance protocol should reuse the roadmap baseline: Windows Release, CPU-only, 10,000 entities, 1,000 frames, three runs, and median/p95 script time and allocations compared with equivalent C++ ECS work. Treat Lua as failing the current performance gate only if p95 exceeds twice the C++ result in all three runs. Record hardware, compiler, backend, and workload details; do not include GPU time. Define an additional GC-pause threshold before using it as a pass/fail criterion.

## Memory management and garbage collection

An ECS/RTS-optimized custom garbage collector is a long-term design aspiration, not a first-prototype requirement. Begin evaluation with LuaJIT's existing collector and measure allocation rate, peak script heap, GC pause distribution, and frame-time impact under representative workloads. A custom collector, LuaJIT fork, or alternative runtime should be considered only if reproducible measurements show that the baseline misses agreed requirements and simpler allocation/API changes are insufficient.

Because LuaJIT's collector is integrated with its VM, replacing it is a separate high-cost architecture decision; passing a custom allocator to LuaJIT would not by itself replace its collector. No custom GC behavior or performance result is claimed here.

## Capability boundary and threat model

DSL code should receive no ambient operating-system access or arbitrary file access. It should call only individually approved engine capabilities. If a filesystem operation is needed, expose only selected operations and constrain paths to the project root; do not inherit the complete `FileSystem` API automatically. Dangerous standard/runtime facilities such as `io`, `os`, `debug`, package/dynamic loading, and LuaJIT FFI should not be exposed to game scripts.

This is an API capability boundary for trusted project game code, not OS-level isolation. It does not promise safety against malicious or compromised projects, untrusted mods, or native-code vulnerabilities in the engine or LuaJIT. Strong isolation for untrusted content would require a separately scoped process/OS security design.

## Decisions required before implementation

- Final primitive type names and widths; overflow, casts, integer division, floating-point, and serialization semantics.
- The meaning and encoding of `char` and `string`, including ownership and lifetime across the VM boundary.
- Exact grammar and which Luau-inspired constructs are adopted; Luau compatibility is not assumed.
- ECS query syntax, component access guarantees, deferred-command API, scheduling, and threading model.
- The first compiler prototype's lowering strategy and how it fits the shared Runtime backend contract.
- Supported LuaJIT platforms, interpreter fallback validation, and deployment/update policy.
- Quantitative GC pause, heap, and allocation budgets, to be set from representative measurements before deciding whether LuaJIT's collector is insufficient.
- The approved capability inventory, including whether any narrowly scoped filesystem operations are needed.

## Scope of this brief

This document records goals, constraints, and open design questions. It does not start DSL compiler/VM implementation, change current Lua behavior or backend selection, modify CMake targets, or authorize Editor work. The DSL remains a future decision-gated direction; see the [roadmap](ROADMAP.md).