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
- **Initial glTF 2.0 workflow:** static triangle mesh import from `.glb`, node transforms, embedded PNG base-color textures, `MASK` cutoff and basic `BLEND` alpha blending, 3D viewport placement, and asset-ID-based GPU resource resolution after reopening a scene. This is not full glTF material/animation support.
- **Scene/Physics persistence:** SceneSerializer v4 stores sprite and 2D/3D Physics settings; v1-v3 files remain readable. Runtime Physics velocities and GPU handles are not persisted.

These are early 2D/3D building blocks, not a complete game/editor workflow or a production-ready engine.

## Next development goals

### 1. Extend GLB and 3D visual workflows

- Automated GLB coverage for malformed files, resource rollback, real asset import, and scene reopen is in place; keep expanding it with new material features.
- Completed: GLB embedded PNG base-color textures, UV0, `MASK`/basic `BLEND`, imported normals with geometric fallback, metallic/roughness factors, and basic GGX/Cook-Torrance shading with a fixed directional light. Normal maps and metallic-roughness textures remain unsupported and report explicit errors. Vulkan integration tests cover rollback, the real `TrafficCone.glb`, scene reopen, and material rendering.
- Design requirements and resource lifetimes for skinning/animation, indexed geometry, and external URI buffers; report unsupported cases explicitly.

### 2. Mature editor workflows

- Add undo/redo, keyboard shortcuts, and clear error/rollback behavior for content and scene operations.
- Move beyond center-point viewport selection; improve placement with 3D raycast/hit testing.
- Define and measure requirements for an asset metadata/GUID catalog, import pipeline, and hot reload before implementing.
- Expand regression/automation coverage for DPI/resize, GPU resource ownership, and scene save/load.

### 3. 2D rendering and performance

- Add sprite batching, sprite sheets/animation, and additional image importers as needed.
- Measure frame interpolation, visibility/culling, and bottlenecks in high-entity-count strategy scenes.

### 4. Prepare Lua scripting for game development

- Add script component/instance lifecycle and controlled World integration.
- Add game callbacks such as `OnCreate`, `OnUpdate`, and `OnDestroy`.
- Design safe/deferred handling of structural ECS changes requested by scripts.
- Define and test the supported common script API across LuaJIT and Lua 5.4.
- Measure memory usage, error reporting, and script execution budgets before addressing them.

### 5. ECS persistence and engine/platform scope

- Define an explicit reflection/metadata and scene-serialization contract for custom ECS components.
- Mature module APIs, lifecycle rules, and examples.
- Maintain Debug/Release configurations and automated tests.
- Plan non-Windows support as a separate compatibility and validation phase.
- Improve memory, loading, and rendering bottlenecks based on measurements.

## Alpha editor and content goals

These goals were added to the alpha scope after the current GLB/PBR and editor-workflow phases; they are not implemented features yet. Content formats should be safe, deterministic, versioned where appropriate, and produce actionable errors.

- **Audio:** Integrate the Audio module into the Editor; recognize, preview/play, and stop WAV and OGG Vorbis assets. Test asset lifetimes, channel/volume controls, and malformed-file behavior.
- **JSON data:** Use JSON for scenes, game data, and asset metadata. Define schema versions, validation, actionable error locations/messages, and backward-compatible scene reading or an explicit migration policy.
- **TOML configuration:** Store project and Editor configuration separately from JSON data; validate defaults, malformed-file behavior, and atomic saves.
- **TrueType fonts:** Load TTF fonts for the Editor UI; verify source errors, reload/cleanup, and DPI scaling.
- **3D models:** Add OBJ import alongside existing glTF 2.0/GLB support. Initial scope is static meshes; define supported geometry, normals/UVs, OBJ/MTL material limits, and malformed-file behavior.
- **2D images/textures:** Add JPEG/JPG and KTX2 alongside existing PNG support. Define supported GPU formats and KTX2 transcode/fallback behavior; verify memory/resource cleanup and Content Browser preview.

**Alpha acceptance gate:** Each format is identified correctly in the Content Browser; valid assets load/preview or work in scenes; malformed and unsupported content reports actionable errors; project/scene data passes versioning and migration tests.

## Longer-term areas to evaluate

- Lua script hot reload and editor debugging tools.
- A more complete asset import/build pipeline and project format.
- Systems and rendering performance at high entity counts for strategy games.
- Linux and macOS support; research Vulkan/MoltenVK for the macOS graphics path.
- Mobile support if requirements and use cases justify it.

Consoles, Web, DirectX, and Metal are outside the current target scope. Jolt will be used for 3D physics and Box2D for 2D; writing custom physics engines is not planned. Having both 2D and 3D pipelines does not imply feature parity or equal production maturity.

## Roadmap notes

- No delivery dates are guaranteed.
- Priorities may change as prototypes are completed and measured needs become clearer.
- A completed foundational module does not imply all production features for that module are finished.
