# Stratium Engine roadmap

**Language:** English · [Türkçe](tr/ROADMAP.md)

Stratium Engine is a modular C++20 game engine targeting both 2D and 3D game development, focused on strategy and real-time strategy games. This roadmap summarizes early foundations and future goals; it is not a claim of a finished product.

## Completed foundations

- **Core and World:** Engine lifecycle, ECS Registry ownership, and entity management.
- **Transforms:** Local/world transforms, parent-child hierarchies, and world-matrix updates.
- **Timing:** Fixed timestep, frame-delta clamping, fixed/update callbacks, and Physics stepping.
- **3D graphics:** SDL_GPU/Vulkan mesh rendering, perspective camera/viewport, and World `MeshRender` synchronization.
- **Physics:** Jolt integration and synchronization of static, dynamic, and kinematic bodies with Transforms.
- **2D graphics:** SDL_GPU/Vulkan colored-mesh pipeline, alpha blending, orthographic camera, and ECS `MeshRender2D`/Transform/layer rendering.
- **2D physics:** A fixed-step Box2D world with body-to-Transform synchronization.
- **Audio and Input:** Audio playback with miniaudio; keyboard, mouse, and event processing with SDL3.
- **Initial asset infrastructure:** Root-restricted file loading, in-memory cache, and generation-checked handles.
- **Lua-first Runtime host:** `StratiumEngine.Runtime.exe` runs project `main.lua` with `init`, `update(dt)`, `draw`, and `quit` callbacks; it binds Core and ScriptEngine without making Core depend on Scripting.
- **CPU asset pipeline:** typed model data, OBJ/MTL import, and `.gltf`/`.glb` glTF 2.0 core CPU import now live in Assets, including sparse accessors, scenes, core PBR metadata, images, animation, skins, and morph targets. CPU import owns no GPU handles; Runtime/Renderer limits are documented in [asset formats](ASSET_FORMATS.md).
- **Initial scripting infrastructure:** LuaJIT/Lua 5.4 runtime selection through sol2, basic World/Transform bindings, and restricted standard-library access.
- **Editor runtime foundation:** named entities, versioned Transform/hierarchy scenes and stable mesh asset IDs, Engine Play/Pause, 2D/3D viewport rendering, an SDL_GPU overlay integration seam, and Engine-owned AssetManager lifecycle.
- **Initial editor slice:** a separate `modules/editor` Dear ImGui target with dockable panels, dark/light themes, ECS hierarchy/Transform editing, interactive 2D/3D scene view, scene load/save, Play/Pause, and a Lua console.
- **Editor workflow:** device-theme following and edit-scene snapshot/restore when entering and stopping Play mode.
- **Editor content workflows:** scene/asset persistence, unsaved-change protection, PNG Asset Inspector and 2D sprite drag-and-drop, plus external VS Code integration.
- **Simplified Editor and scene types:** File System, Asset Inspector, Audio, and Debugger are separate panels; Scene and Game are distinct panels. New projects start with a 2D Camera/Light/Quad scene, while new 3D scenes contain Camera/Light/Cube; 2D and 3D renderables cannot be mixed in one scene. SceneSerializer v7 persists scene type, Camera, Light, and Sprite Sheet metadata/playback state; versions 1–6 remain readable.
- **Frozen legacy Editor workflow:** The existing Editor GPU path remains static-mesh-focused; no Editor source, feature, or bug-fix work is planned before Beta. It is not the Alpha Lua Runtime path and is not changed by the shared Assets importer work.
- **Scene/Physics persistence:** SceneSerializer v5 stores sprite, 2D/3D Physics, and Lua Script asset settings; v1-v4 files remain readable. Runtime Physics velocities and GPU handles are not persisted.

These are early 2D/3D building blocks, not a complete game/editor workflow or a production-ready engine.

## Core-first priorities

### 1. Runtime reliability baseline (current priority)

- The initial gate is passing the Runtime-only `windows-debug` and `windows-release` configure, build, and CTest steps in `.github/workflows/windows.yml`. The Editor source and its build/tests are isolated on `editor-dev` and are not part of `main` CI.
- This gate covers registered CPU-based Runtime CTest tests; Editor CPU and SDL_GPU/Vulkan integration tests remain on `editor-dev` and are outside the Alpha `main` validation pipeline.
- Reliability work starts with ECS/Core lifecycle, scene serialization/migration, error behavior, and resource-ownership regressions identified by existing tests and bug data.

### 2. Editor deferred to Beta

- The standard Alpha CMake configuration excludes the Editor and its UI-only dependencies. Its source and build configuration are preserved on `editor-dev`; the Editor remains frozen until Beta.
- The Editor module is fully frozen until Beta: no feature, maintenance, or bug-fix edits are in scope during Alpha. Core/runtime work and the Lua host remain independent of Editor.

### 3. Other product scope deferred

Windows export and platform expansion do not resume until runtime reliability work is complete and reconsidered. Editor product development remains deferred to Beta. The product goals below describe deferred scope, not the current implementation priority.

### Alpha Framework target — Lua-first 2D and 3D

Alpha targets Editor-free game projects launched through the Lua `main.lua` Runtime for both 2D and 3D. These are separate use cases with separate maturity and acceptance tracks; the shared Framework goal does not promise equal feature parity across modules.

- **2D acceptance track:** A Lua project runs through `StratiumEngine.Runtime.exe` and exercises application callbacks, input, entity transforms, and orthographic quad or sprite rendering. `../examples/lua-2d` is the current 2D example. Validate the CPU/runtime path with deterministic tests and a frame-limited Runtime smoke run; report SDL_GPU/Vulkan rendering checks separately.
- **3D acceptance track:** A distinct Lua Runtime sample demonstrates 3D scene mode, a perspective camera, and instancing/rendering a model within the documented Runtime limits. The existing 3D renderer demos are C++ examples and do not by themselves establish Lua Framework acceptance. Validate CPU asset/API behavior with deterministic tests and verify rendered output separately when Vulkan is available.
- Assess each track on its own evidence. The 3D Runtime currently supports triangle-based model rendering, base-color texture sampling, and CPU skin/morph updates; unsupported content and the remaining renderer limits are documented under [Runtime rendering coverage](#1-runtime-rendering-coverage-beyond-the-cpu-importer).

### DSL prototype status and remaining gates

Lua remains the primary Alpha/Beta language. A separate static DSL compiler now emits Lua 5.1 source and a `.dslmap`; an experimental Runtime path runs it only on LuaJIT 2.1, with no PUC Lua fallback. The current capability slice covers lifecycle, math, basic entity operations, keyboard queries, and Transform; it is not a complete ECS/game API or a platform support promise.

- **Typing:** Use a fixed corpus of at least 20 valid and 20 intentionally invalid script/API cases. Record which invalid cases are rejected before execution and which valid cases pass; Lua's static type-rejection baseline is `0` because it is dynamically typed, and runtime validation is measured separately.
- **ECS authoring:** Specify typed ECS query/iteration and component runtime access before expanding the prototype. The current grammar has no collections or entity-query API, so it cannot express the planned workload; record missing capabilities as design/API gaps.
- **Performance:** Defer the CPU-only 10,000-entity/1,000-frame Windows Release comparison until ECS query/iteration semantics exist. Do not substitute a numeric-loop proxy or report unmeasured script/C++ timing, allocation, or GC results. Once expressible, use three runs and record median/p95 with hardware/compiler/backend; exclude GPU time.
- **Capabilities:** Inventory every exported `stratium.*` operation and map 100% to documented, explicitly approved capabilities. The current Lua restrictions on `io`, `os`, `debug`, package loading, and arbitrary file access are not an OS security sandbox; any future filesystem operation must be individually approved and project-root bounded.
- **Maintenance/integration:** For the same representative API change, record source files/targets touched and median clean plus incremental Windows Debug/Release build times over three runs. Core must remain independent of every scripting backend; compare added compiler/VM targets and duplicated API maintenance before approving a transition.

The Runtime has a narrow Lua/DSL application-backend boundary, and Core remains backend-independent. LuaJIT 2.1 now builds directly through CMake with `clang-cl` on Windows (no MinGW required) and passed 25/25 CTest locally in both `windows-debug` and `windows-release`, including JIT and interpreter DSL Runtime tests. The legacy MinGW preset and CI job remain removed; `.github/workflows/windows.yml` is now configured for Clang-cl + `STRATIUM_LUA_BACKEND=LUAJIT` (remote CI run pending). The DSL goal remains static typing and ECS-centered authoring without ambient OS or arbitrary filesystem access; project game code is trusted, so this is not a security guarantee for untrusted mods.

The [DSL design brief](DSL_DESIGN.md) records the implemented compiler/Runtime slice, capability limits, LuaJIT validation evidence, and the deferred ECS benchmark/design gates. No custom GC behavior or measured DSL performance claim is made.

### Alpha delivery phases — planning estimates

The first five phases are estimated at **15–20 work weeks** in total. The **4–6 calendar-month** estimate includes integration, rework, and risk allowance; it is not a committed delivery date. Phase 6 is Beta preparation and is outside the Alpha estimate.

#### Phase 1 — Core and Runtime reliability (3–4 weeks)

- Close deterministic regression gaps in ECS entity/component lifecycle, Registry iteration and `DeferredCommands`, scene serialization/errors/migrations, Physics–Transform synchronization, asset-handle cleanup, and Runtime lifecycle.
- Reconcile API and validation claims with the implementation; establish clean Windows `windows-debug` and `windows-release` configure/build/CTest gates.
- Keep CPU CTest, frame-limited Runtime smoke, Vulkan/GPU checks, and real audio-device validation as separately reported results.

**Exit criteria:** Clean Windows Debug and Release CPU gates pass and identified reliability gaps have deterministic tests; GPU and device checks are reported separately.

#### Phase 2 — Module hardening (3–4 weeks)

- Validate Graphics resource/frame/resize lifecycle, Audio/Input error paths, Assets importer regressions, and cross-module API contracts with reproducible tests.
- Verify LuaJIT and Lua 5.4 in their supported, separate build/toolchain configurations; do not infer one backend's result from the other.
- Keep CPU tests separate from Vulkan/GPU and real-device validation; prioritize additional refactoring only when build or regression evidence supports it.

**Exit criteria:** Critical module acceptance tests pass, each Lua backend's result is explicit, and GPU/device-only limitations are recorded independently.

#### Phase 3 — End-to-end game-development test (3–4 weeks)

- Keep `../examples/lua-2d` as the 2D acceptance path: a frame-limited Runtime run exercises lifecycle, input, entity transforms, and orthographic quad/sprite rendering; validate CPU behavior deterministically and report Vulkan rendering separately.
- Provide a separate `examples/lua-3d/main.lua` path that selects a 3D scene, configures a perspective camera, loads a bundled glTF model, and creates a Runtime model instance without a per-game C++ host or Editor.
- Add deterministic CPU coverage that loads the 3D sample through ScriptEngine and AssetManager and checks scene mode, camera configuration, and model import; a frame-limited Vulkan run must separately verify visible rendering.
- Integrate input, audio, physics, and Runtime APIs, then verify both samples from a clean project directory without a per-game C++ host or Editor.
- State save/load boundaries explicitly: `SceneSerializer` stores scene data, `JsonDataSerializer` handles general game payloads, and custom ECS component persistence is a separate contract and decision.
- Report deterministic CPU checks, frame-limited Runtime smoke, Vulkan rendering, and real audio-device checks separately.

**Exit criteria:** Reproducible 2D and 3D Lua sample workflows, deterministic CPU acceptance for each path, separate Runtime/Vulkan/device evidence, and documented save/load scope. The tracks are assessed independently and do not imply feature parity.

#### Phase 4 — Strategy-game infrastructure (4–5 weeks)

- Treat grid/hex, spatial partitioning, pathfinding, selection/picking, sprite batching/culling, and large-scene benchmarking as separate prototypes and measurement slices.
- Establish representative Windows Release workloads and record entity counts, frame/update p50/p95, memory/allocation data, and relevant build/backend context before selecting optimization work.
- Prioritize only prototypes justified by measured game needs; these systems are not all mandatory Alpha exit requirements.

**Exit criteria:** Repeatable large-scene measurements and explicit outcomes for selected prototypes; no architecture rewrite or optimization is committed without evidence.

#### Phase 5 — Alpha product evaluation (2–3 weeks)

- Review user documentation, API clarity, Runtime error reporting, sample projects, and acceptance tests against actual behavior.
- Verify that a new developer can follow the guide to create and run a Lua project from a clean directory; assess 2D and 3D acceptance separately without claiming feature parity.
- Review outstanding risks and issue a documented Beta go/no-go decision using distinct Windows CPU, backend, Runtime smoke, GPU, and device results.

**Exit criteria:** A new developer can create and run the sample project from the guide; the Alpha checklist and Beta go/no-go are documented.

#### Phase 6 — Beta preparation (next stage; excluded from Alpha estimate)

- Start only after the Phase 5 Beta decision and explicit scope authorization. Reconsider Editor development, Editor/Runtime integration, asset workflows, UX/debug tools, and Windows export as separately gated work.
- Keep all Editor source, feature, and bug-fix work frozen during Alpha. Windows export creates no Linux/macOS support commitment.

**Exit criteria:** Beta scope and any Editor restart are explicitly approved, with acceptance and validation gates for each approved work item.

## Deferred product features

### 1. Runtime rendering coverage beyond the CPU importer

- CPU CTest now covers `.gltf`/`.glb` core import, dense/sparse accessors, scenes, PBR/image metadata, animation sampling, skin palettes, and morph deformation; the Lua Runtime exposes model load/instance/animation controls.
- Runtime currently uploads triangle-based meshes, base-color textures, and scalar material values; other PBR texture slots are preserved as CPU data but are not yet sampled by the Renderer. Shear/perspective node matrices and point/line topologies fail explicitly at Runtime instantiation.
- The Editor GPU workflow remains frozen and unchanged through Alpha. Optional glTF extensions are rejected explicitly; see [asset formats](ASSET_FORMATS.md) for importer and Runtime limits.

### 2. Mature editor workflows

- **Complete:** Undo/redo, keyboard shortcuts, and reversible scene-editing operations.
- **Complete:** 2D/3D viewport selection and ray-based placement, with GUI-independent coordinate/hit-test regressions.
- **Complete (initial slice):** A path-based asset catalog, deterministic scanning, and import validation. GUID migration, import settings, and hot reload are separate scope.
- Completed: Vulkan Editor integration tests cover save/discard/cancel decisions for New/Load Scene and restore the edit-scene snapshot, dirty state, and 2D/3D scene mode across Play/Stop. Real GUI mouse/keyboard automation still requires manual verification.
- **Complete:** Editor Scene `1x (Off)`, `2x`, `4x`, and `8x (Max)` MSAA; GPU support is checked, Scene color resolves to the swapchain, and the UI overlay renders in a single-sample pass.
- **Complete (initial slice):** Camera component settings drive the Game panel's 2D orthographic or 3D perspective view; Light components are editable and serialized, and the first enabled scene Light currently affects 3D rendering.
- Expand remaining regression/automation coverage for DPI/resize, GPU resource ownership, and scene save/load error paths.

### 3. 2D rendering and performance

- **Completed (first slice):** PNG Sprite Sheet `.png.sprites.json` grid metadata, frame/FPS/loop/ping-pong playback, Inspector controls, Lua play/pause/set-frame APIs, scene persistence, and UV frame selection over one GPU texture. Named regions, padding/spacing, and metadata hot reload are the next slice.
- Add sprite batching, culling, and additional image importers as needed.
- Measure frame interpolation, visibility/culling, and bottlenecks in high-entity-count strategy scenes.

### 4. Prepare Lua scripting for game development

The Lua-first Runtime host, lifecycle callbacks, and allowlisted subsystem bindings are implemented; model loading and animation control are available through the Assets and Graphics Lua modules.

The Lua API remains intentionally narrower than a compatibility layer such as LÖVE2D. Future API expansion is separate scope; existing Runtime lifecycle and error/resource-boundary regressions remain part of the reliability work.

- **Completed:** SceneSerializer v5 stores `LuaScriptComponent` asset IDs and enabled state; v1-v4 scenes remain compatible.
- **Completed:** Separate Lua environments per entity with `on_start(self)`, fixed-step `on_tick(self, dt)`, per-frame `on_update(self, dt)`, and `on_destroy(self)` callbacks.
- **Completed:** `require("stratium")` exposes Entity, Transform, and Math modules through an allowlist. LuaJIT FFI and file/system/debug access are disabled; vectors use `glm::vec3` userdata.
- **Completed:** The Inspector attaches/enables scripts, and file changes hot-reload during Play. Optional `on_save`/`on_reload` callbacks migrate state.
- **Completed:** Each load/callback has a 200,000-instruction budget; a failing instance is disabled without stopping other entity scripts. Script assets are limited to 1 MiB.
- **Completed:** Lifecycle, hot reload, and entity destruction during callbacks are tested with both LuaJIT and Lua 5.4 backends.
- **Completed:** Lua Script components added, enabled, or reassigned during Play are reconciled; the old instance receives `on_destroy` before the replacement receives `on_start`. Start, tick, update, and stop callbacks run in deterministic entity-index order.
- **Completed:** Allowlisted Lua modules expose Core/ECS, Input, Audio, Physics, Assets, and Graphics. Assets reads text and imports CPU `.gltf`/`.glb` model resources; Graphics creates Runtime model instances and controls animation playback. Editor is not exposed to Lua.
- **Completed:** Lua `on_collision(self, event)` dispatches 2D/3D contact begin/end events per entity in deterministic order; event-queue overflow is reported as an explicit runtime error.
- `DeferredCommands` batches structural work outside Registry iteration; commands enqueued during a batch run on the next flush. Runtime model creation rejects Registry iteration and rolls back partial entity/mesh setup; future structural APIs must preserve these boundaries.

#### Phase 2 — Lua runtime resource limits and error observability (complete)

- Entity scripts use separate environments but share one `lua_State`. The heap quota therefore applies to the whole `ScriptEngine` VM, not individual entities; per-entity quotas are out of scope unless this architecture changes.
- Measured empty-VM/library baselines were 5,199/12,100 bytes on Lua 5.4 and 12,916/25,012 bytes on LuaJIT. One started script environment used about 52,645–64,754 bytes, and four environments 138,894–139,142 bytes. Based on these measurements, a custom allocator enforces a 64 MiB hard limit per `ScriptEngine` VM. C++/Audio/Assets allocations outside the Lua heap are not included.
- Allocation/reallocation/free and quota exhaustion are accounted for; load, callback, and hot-reload failures include script asset, entity, and callback context in Editor Output/Inspector. Repeated diagnostics are deduplicated.
- Tests cover allocator boundaries and growth/shrink/free, load/callback/hot-reload failures, instance isolation, recovery, and cleanup. The 200,000-instruction budget is preserved; neither it nor the heap quota is a security sandbox.
- **Phase 2 acceptance gate: passed.** Full builds/CTest passed **22/22** on LuaJIT Debug, LuaJIT Release, and Lua 5.4 Debug.
- Out of scope: per-entity heap quotas, a native debugger, and a security sandbox for untrusted scripts. Debugger tooling can be considered as a later phase.

## Deferred product phases

The Editor project-hub work describes existing Editor foundations, not the Alpha Lua Runtime path; Editor work remains frozen through Alpha. Windows export is considered only after the Phase 5 Beta go/no-go and separate scope authorization. No Linux/macOS support is promised.

### 1. Editor-first project hub and workspace redesign — implemented

- The Editor starts in a project hub without loading a scene. Create/import, display-name editing, favorites, sorting, search, shallow scans of a user-selected folder, and non-destructive list removal are available.
- The per-user project library is versioned and atomically replaced. Imports validate versioned project settings and the startup scene; scans inspect only the selected directory and immediate child directories.
- Opening a project loads its configured startup scene and enters the existing Play/Stop-capable workspace. Window titles are `Stratium Engine` or `<scene> - <project> - Stratium Engine`, with no `Editor` suffix.
- Only `Stratium Dark` and `Stratium Light` are offered. UI scale and theme persist; legacy system-theme settings migrate to Dark. The Alpha UI remains English-only without a language selector.
- Inter, JetBrains Mono, and the Lucide icon font are distributed beside the Editor with their upstream licenses. New identifiers follow `snake_case`; unrelated engine identifiers and existing APIs/formats were not mass-renamed.
- Focused automated tests cover project-library operations/validation, preference migration, and startup/title behavior.

**Acceptance gate:** Automated project, preference, and title/startup tests pass. GUI dialog and GPU rendering behavior still requires a manual smoke check.

### 2. Windows game export — candidate after the reliability gate

Start Windows export only if separately approved after the Phase 5 Beta go/no-go; the following are acceptance criteria if approved.

- Export a portable Windows game build from the Editor after validating project settings, the startup scene, and required assets/runtime dependencies.
- Keep the export pipeline separate from Editor UI; report which project, asset, or setting failed and never leave an incomplete output that looks successful.
- Verify clean-directory exports, dependency collection, reproducible builds, and launching the exported game independently of the Editor.

**Acceptance gate:** An exported sample project launches from a clean target directory on Windows and loads its startup scene and required assets; malformed project/asset inputs produce actionable errors.

### 3. Linux Engine/Editor support — not planned

Linux is not an official development/validation target, and no support commitment is made. Only a separate scope decision could initiate an evaluation of CMake/dependencies, SDL3/SDL_GPU/Vulkan, file paths, and CI/testing; GPU validation would be reported only for a suitable device/environment.

### 4. Linux game export — not planned

Linux export is out of scope unless Linux Engine support is separately approved. If approved, define separate acceptance criteria for runtime dependencies, asset packaging, file permissions, case-sensitive paths, clean output directories, and launch verification.

### Ongoing ECS persistence and engine/platform scope

- Define an explicit reflection/metadata and scene-serialization contract for custom ECS components.
- Mature module APIs, lifecycle rules, and examples.
- Maintain Debug/Release configurations and automated tests.
- Windows remains the official development/validation target. Linux/macOS support and exports are not promised; each expansion requires a separate decision.
- Improve memory, loading, and rendering bottlenecks based on measurements.

## Alpha content scope — current status

Audio, JSON, TOML, TTF, OBJ/MTL, glTF 2.0 core CPU import, PNG/JPEG decode, and initial-scope KTX2 integration are implemented in their documented scopes. This does not create a new Editor feature priority; Editor remains frozen until Beta. Content formats should be safe, deterministic, versioned where appropriate, and produce actionable errors.

- **Audio — complete:** The Editor recognizes WAV and OGG Vorbis assets and provides preview play/stop and volume controls in the Asset Inspector. Audio tests cover WAV/OGG decoding and playback, volume, stopping, and malformed OGG errors; the Editor GPU integration test verifies preview/stop.
- **JSON data — complete:** SceneSerializer and Asset Catalog use versioned JSON while retaining legacy scene/catalog compatibility and migration. `JsonDataSerializer` serializes and deserializes arbitrary game-data payloads in a `stratium.data` v1 envelope; it rejects unknown versions and malformed/missing fields without modifying the output on failure.
- **TOML configuration — complete:** The project startup scene is stored in `.stratium/project.toml`, and Editor theme/MSAA preferences in `editor.toml` under the user preferences directory. Both documents have format/version fields; missing files use defaults and malformed/unsupported files report errors. Legacy `.ini` settings remain readable, Editor preferences migrate to TOML, and new writes are atomic. Dear ImGui's layout file remains `layout.ini`.
- **TrueType fonts — complete:** The File System recognizes `.ttf` assets; the Asset Inspector can select/reload an Editor font or restore the built-in default. Paths are confined to project `assets/`, sources are validated before atlas loading and limited to 32 MiB, atlas changes run outside ImGui frames, and font lifetime/DPI scaling are handled.
- **3D models — CPU import and Lua Runtime slice:** OBJ/MTL supports the documented static geometry/material subset. Assets imports glTF 2.0 core scenes, mesh attributes, core PBR/image data, animation, skins, and morph targets; Lua loads model resources and creates Runtime instances. Runtime currently supports triangle rendering, base-color texture sampling, and CPU skin/morph updates; Editor scene placement remains frozen and is not part of this Alpha path.
- **2D images/textures — JPEG/JPG complete:** `.jpg`/`.jpeg` extensions are recognized case-insensitively; SDL_image/STB decodes JPEG to RGBA8 for Asset Inspector validation, viewport sprite placement, and GPU upload. Encoded images are limited to 128 MiB, dimensions to 16384 per edge and 64 million pixels total; malformed files report explicit errors.
- **2D images/textures — KTX2 complete (initial scope):** Single-layer 2D `R8G8B8A8_UNORM`/`SRGB` KTX2 with validated descriptors is supported; the base mip is uploaded as RGBA8 and the sRGB GPU format is preserved. Limits are 128 MiB per file, 16384 pixels per edge, and 64 million pixels. Basis/ETC1S/UASTC and other supercompression, GPU block-compressed formats, arrays, cubemaps, and 3D textures have no transcode/fallback and are rejected with actionable errors. Mip tables are validated, but only the base mip is used.

**Alpha acceptance gate:** Each format is identified correctly in the File System; valid assets load/preview or work in scenes; malformed and unsupported content reports actionable errors; project/scene data passes versioning and migration tests.

## Longer-term areas to evaluate

- Breakpoint/debugger integration and script runtime memory measurement/quotas.
- A more complete asset import/build pipeline and project format.
- Systems and rendering performance at high entity counts for strategy games.
- macOS support is not committed; if needed, it requires a separate platform decision and technical evaluation.
- Mobile support if requirements and use cases justify it.

Consoles, Web, DirectX, and Metal are outside the current target scope. Jolt will be used for 3D physics and Box2D for 2D; writing custom physics engines is not planned. Having both 2D and 3D pipelines does not imply feature parity or equal production maturity.

## Roadmap notes

- No delivery dates are guaranteed.
- Priorities may change as prototypes are completed and measured needs become clearer.
- A completed foundational module does not imply all production features for that module are finished.
