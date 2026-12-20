# Stratium Engine roadmap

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
- **Initial scripting infrastructure:** LuaJIT/Lua 5.4 runtime selection through sol2, basic World/Transform bindings, and restricted standard-library access.
- **Editor runtime foundation:** named entities, versioned Transform/hierarchy scenes and stable mesh asset IDs, Engine Play/Pause, 2D/3D viewport rendering, an SDL_GPU overlay integration seam, and Engine-owned AssetManager lifecycle.
- **Initial editor slice:** a separate `modules/editor` Dear ImGui target with dockable panels, dark/light themes, ECS hierarchy/Transform editing, interactive 2D/3D scene view, scene load/save, Play/Pause, and a Lua console.
- **Editor workflow:** device-theme following and edit-scene snapshot/restore when entering and stopping Play mode.
- **Editor content workflows:** scene/asset persistence, unsaved-change protection, PNG Asset Inspector and 2D sprite drag-and-drop, plus external VS Code integration.
- **Simplified Editor and scene types:** File System, Asset Inspector, Audio, and Debugger are separate panels; Scene and Game are distinct panels. New projects start with a 2D Camera/Light/Quad scene, while new 3D scenes contain Camera/Light/Cube; 2D and 3D renderables cannot be mixed in one scene. SceneSerializer v6 persists scene type, Camera, and Light data.
- **Initial glTF 2.0 workflow:** static triangle mesh import from `.glb`, node transforms, embedded PNG base-color textures, `MASK` cutoff and basic `BLEND` alpha blending, 3D viewport placement, and asset-ID-based GPU resource resolution after reopening a scene. This is not full glTF material/animation support.
- **Scene/Physics persistence:** SceneSerializer v5 stores sprite, 2D/3D Physics, and Lua Script asset settings; v1-v4 files remain readable. Runtime Physics velocities and GPU handles are not persisted.

These are early 2D/3D building blocks, not a complete game/editor workflow or a production-ready engine.

## Next development goals

### 1. Extend GLB and 3D visual workflows

- Automated GLB coverage for malformed files, resource rollback, real asset import, and scene reopen is in place; keep expanding it with new material features.
- Completed: GLB embedded PNG base-color textures, UV0, `MASK`/basic `BLEND`, imported normals with geometric fallback, metallic/roughness factors, and basic GGX/Cook-Torrance shading with a fixed directional light. Normal maps and metallic-roughness textures remain unsupported and report explicit errors. Vulkan integration tests cover rollback, the real `TrafficCone.glb`, scene reopen, and material rendering.
- Design requirements and resource lifetimes for skinning/animation, indexed geometry, and external URI buffers; report unsupported cases explicitly.

### 2. Mature editor workflows

- **Complete:** Undo/redo, keyboard shortcuts, and reversible scene-editing operations.
- **Complete:** 2D/3D viewport selection and ray-based placement, with GUI-independent coordinate/hit-test regressions.
- **Complete (initial slice):** A path-based asset catalog, deterministic scanning, and import validation. GUID migration, import settings, and hot reload are separate scope.
- Completed: Vulkan Editor integration tests cover save/discard/cancel decisions for New/Load Scene and restore the edit-scene snapshot, dirty state, and 2D/3D scene mode across Play/Stop. Real GUI mouse/keyboard automation still requires manual verification.
- **Complete:** Editor Scene `1x (Off)`, `2x`, `4x`, and `8x (Max)` MSAA; GPU support is checked, Scene color resolves to the swapchain, and the UI overlay renders in a single-sample pass.
- **Complete (initial slice):** Camera component settings drive the Game panel's 2D orthographic or 3D perspective view; Light components are editable and serialized. Scene-light shading is not implemented yet.
- Expand remaining regression/automation coverage for DPI/resize, GPU resource ownership, and scene save/load error paths.

### 3. 2D rendering and performance

- **Completed (first slice):** PNG Sprite Sheet `.png.sprites.json` grid metadata, frame/FPS/loop/ping-pong playback, Inspector controls, Lua play/pause/set-frame APIs, scene persistence, and UV frame selection over one GPU texture. Named regions, padding/spacing, and metadata hot reload are the next slice.
- Add sprite batching, culling, and additional image importers as needed.
- Measure frame interpolation, visibility/culling, and bottlenecks in high-entity-count strategy scenes.

### 4. Prepare Lua scripting for game development

This work is split into two phases. **Phase 1 is complete**: the lifecycle and allowlisted subsystem bindings were validated with LuaJIT and Lua 5.4.

- **Completed:** SceneSerializer v5 stores `LuaScriptComponent` asset IDs and enabled state; v1-v4 scenes remain compatible.
- **Completed:** Separate Lua environments per entity with `on_start(self)`, fixed-step `on_tick(self, dt)`, per-frame `on_update(self, dt)`, and `on_destroy(self)` callbacks.
- **Completed:** `require("stratium")` exposes Entity, Transform, and Math modules through an allowlist. LuaJIT FFI and file/system/debug access are disabled; vectors use `glm::vec3` userdata.
- **Completed:** The Inspector attaches/enables scripts, and file changes hot-reload during Play. Optional `on_save`/`on_reload` callbacks migrate state.
- **Completed:** Each load/callback has a 200,000-instruction budget; a failing instance is disabled without stopping other entity scripts. Script assets are limited to 1 MiB.
- **Completed:** Lifecycle, hot reload, and entity destruction during callbacks are tested with both LuaJIT and Lua 5.4 backends.
- **Completed:** Lua Script components added, enabled, or reassigned during Play are reconciled; the old instance receives `on_destroy` before the replacement receives `on_start`. Start, tick, update, and stop callbacks run in deterministic entity-index order.
- **Completed:** Allowlisted Lua modules now expose Core/ECS, Input, Audio, Physics, Assets, and Graphics. Physics is limited to body-state/raycast queries and bounded begin/end contact events; Assets only reads text, Graphics only reports availability, and Editor is not exposed to Lua.
- **Completed:** Lua `on_collision(self, event)` dispatches 2D/3D contact begin/end events per entity in deterministic order; event-queue overflow is reported as an explicit runtime error.
- `DeferredCommands` batches structural work outside Registry iteration; commands enqueued during a batch run on the next flush. The current script API calls World operations outside Registry iteration; defer/rollback semantics must be designed as the structural API expands.

#### Phase 2 — Lua runtime resource limits and error observability (complete)

- Entity scripts use separate environments but share one `lua_State`. The heap quota therefore applies to the whole `ScriptEngine` VM, not individual entities; per-entity quotas are out of scope unless this architecture changes.
- Measured empty-VM/library baselines were 5,199/12,100 bytes on Lua 5.4 and 12,916/25,012 bytes on LuaJIT. One started script environment used about 52,645–64,754 bytes, and four environments 138,894–139,142 bytes. Based on these measurements, a custom allocator enforces a 64 MiB hard limit per `ScriptEngine` VM. C++/Audio/Assets allocations outside the Lua heap are not included.
- Allocation/reallocation/free and quota exhaustion are accounted for; load, callback, and hot-reload failures include script asset, entity, and callback context in Editor Output/Inspector. Repeated diagnostics are deduplicated.
- Tests cover allocator boundaries and growth/shrink/free, load/callback/hot-reload failures, instance isolation, recovery, and cleanup. The 200,000-instruction budget is preserved; neither it nor the heap quota is a security sandbox.
- **Phase 2 acceptance gate: passed.** Full builds/CTest passed **22/22** on LuaJIT Debug, LuaJIT Release, and Lua 5.4 Debug.
- Out of scope: expanding Lua APIs, per-entity heap quotas, a native debugger, and a security sandbox for untrusted scripts. Debugger tooling can be considered as a later phase.

## Product phases after Lua Phase 2

The Editor-first project-hub redesign is implemented. Windows export and Linux support remain subsequent phases and are intentionally not part of that work.

### 1. Editor-first project hub and workspace redesign — implemented

- The Editor starts in a project hub without loading a scene. Create/import, display-name editing, favorites, sorting, search, shallow scans of a user-selected folder, and non-destructive list removal are available.
- The per-user project library is versioned and atomically replaced. Imports validate versioned project settings and the startup scene; scans inspect only the selected directory and immediate child directories.
- Opening a project loads its configured startup scene and enters the existing Play/Stop-capable workspace. Window titles are `Stratium Engine` or `<scene> - <project> - Stratium Engine`, with no `Editor` suffix.
- Only `Stratium Dark` and `Stratium Light` are offered. UI scale and theme persist; legacy system-theme settings migrate to Dark. The Alpha UI remains English-only without a language selector.
- Inter, JetBrains Mono, and the Lucide icon font are distributed beside the Editor with their upstream licenses. New identifiers follow `snake_case`; unrelated engine identifiers and existing APIs/formats were not mass-renamed.
- Focused automated tests cover project-library operations/validation, preference migration, and startup/title behavior.

**Acceptance gate:** Automated project, preference, and title/startup tests pass. GUI dialog and GPU rendering behavior still requires a manual smoke check.

### 2. Windows game export — next

- Export a portable Windows game build from the Editor after validating project settings, the startup scene, and required assets/runtime dependencies.
- Keep the export pipeline separate from Editor UI; report which project, asset, or setting failed and never leave an incomplete output that looks successful.
- Verify clean-directory exports, dependency collection, reproducible builds, and launching the exported game independently of the Editor.

**Acceptance gate:** An exported sample project launches from a clean target directory on Windows and loads its startup scene and required assets; malformed project/asset inputs produce actionable errors.

### 3. Linux Engine and Editor support — after export

- Make CMake and dependencies, SDL3 window/event handling, SDL_GPU/Vulkan rendering, file paths, input/audio/physics, and Editor sources build and run on Linux.
- Validate Linux through WSL. Builds and automated tests must run in WSL; run graphics smoke tests only when WSLg/Vulkan is available and report that limitation explicitly.
- Protect Windows build/test/export behavior from regressions; avoid hiding platform-specific assumptions in shared code.

**Acceptance gate:** Linux Engine and Editor targets configure/build/test in WSL, and sample runtime/Editor startup are verified. If WSL graphics support is unavailable, GPU validation is recorded as skipped, not passed.

### 4. Linux game export — planned

- Extend the shared export pipeline to package a Linux executable, required runtime dependencies, and project assets.
- Verify file permissions, case-sensitive paths, clean output directories, and launch instructions.

**Acceptance gate:** A Linux export runs in WSL and loads its startup scene/assets; Windows export regression tests also pass.

### Ongoing ECS persistence and engine/platform scope

- Define an explicit reflection/metadata and scene-serialization contract for custom ECS components.
- Mature module APIs, lifecycle rules, and examples.
- Maintain Debug/Release configurations and automated tests.
- Validate Linux support through the Engine/Editor/export gates above; keep macOS out of Alpha and plan it for the Beta release.
- Improve memory, loading, and rendering bottlenecks based on measurements.

## Alpha editor and content goals

These goals were added to the alpha scope after the current GLB/PBR and editor-workflow phases. Audio, JSON, TOML, TTF, basic OBJ, JPEG/JPG, and initial-scope KTX2 integration are complete. Content formats should be safe, deterministic, versioned where appropriate, and produce actionable errors.

- **Audio — complete:** The Editor recognizes WAV and OGG Vorbis assets and provides preview play/stop and volume controls in the Asset Inspector. Audio tests cover WAV/OGG decoding and playback, volume, stopping, and malformed OGG errors; the Editor GPU integration test verifies preview/stop.
- **JSON data — complete:** SceneSerializer and Asset Catalog use versioned JSON while retaining legacy scene/catalog compatibility and migration. `JsonDataSerializer` serializes and deserializes arbitrary game-data payloads in a `stratium.data` v1 envelope; it rejects unknown versions and malformed/missing fields without modifying the output on failure.
- **TOML configuration — complete:** The project startup scene is stored in `.stratium/project.toml`, and Editor theme/MSAA preferences in `editor.toml` under the user preferences directory. Both documents have format/version fields; missing files use defaults and malformed/unsupported files report errors. Legacy `.ini` settings remain readable, Editor preferences migrate to TOML, and new writes are atomic. Dear ImGui's layout file remains `layout.ini`.
- **TrueType fonts — complete:** The File System recognizes `.ttf` assets; the Asset Inspector can select/reload an Editor font or restore the built-in default. Paths are confined to project `assets/`, sources are validated before atlas loading and limited to 32 MiB, atlas changes run outside ImGui frames, and font lifetime/DPI scaling are handled.
- **3D models — basic OBJ support complete:** The File System recognizes `.obj`/`.mtl`; static polygon faces are triangulated, positive/negative indices and normals/UVs are supported, along with basic MTL `Kd`, `d`, and `Tr`. The Asset Inspector validates OBJ data on the CPU, and imported models can be placed in a scene and restored after reopening. Limits are 128 MiB per OBJ, 16 MiB per MTL, 1 MiB per line, and 5 million elements; MTL texture maps are explicitly rejected. Object/group splitting, animation, and advanced materials are unsupported.
- **2D images/textures — JPEG/JPG complete:** `.jpg`/`.jpeg` extensions are recognized case-insensitively; SDL_image/STB decodes JPEG to RGBA8 for Asset Inspector validation, viewport sprite placement, and GPU upload. Encoded images are limited to 128 MiB, dimensions to 16384 per edge and 64 million pixels total; malformed files report explicit errors.
- **2D images/textures — KTX2 complete (initial scope):** Single-layer 2D `R8G8B8A8_UNORM`/`SRGB` KTX2 with validated descriptors is supported; the base mip is uploaded as RGBA8 and the sRGB GPU format is preserved. Limits are 128 MiB per file, 16384 pixels per edge, and 64 million pixels. Basis/ETC1S/UASTC and other supercompression, GPU block-compressed formats, arrays, cubemaps, and 3D textures have no transcode/fallback and are rejected with actionable errors. Mip tables are validated, but only the base mip is used.

**Alpha acceptance gate:** Each format is identified correctly in the File System; valid assets load/preview or work in scenes; malformed and unsupported content reports actionable errors; project/scene data passes versioning and migration tests.

## Longer-term areas to evaluate

- Breakpoint/debugger integration and script runtime memory measurement/quotas.
- A more complete asset import/build pipeline and project format.
- Systems and rendering performance at high entity counts for strategy games.
- Plan macOS support for Beta; evaluate its graphics path and Vulkan/MoltenVK compatibility in that phase.
- Mobile support if requirements and use cases justify it.

Consoles, Web, DirectX, and Metal are outside the current target scope. Jolt will be used for 3D physics and Box2D for 2D; writing custom physics engines is not planned. Having both 2D and 3D pipelines does not imply feature parity or equal production maturity.

## Roadmap notes

- No delivery dates are guaranteed.
- Priorities may change as prototypes are completed and measured needs become clearer.
- A completed foundational module does not imply all production features for that module are finished.
