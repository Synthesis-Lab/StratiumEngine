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

These are early 2D/3D building blocks, not a complete game/editor workflow or a production-ready engine.

## Next development goals

### 1. Improve editor runtime and content contracts

- Resolve stable 2D/3D mesh asset IDs to Renderer resources and restore handles after scene loading.
- Persist Physics collider/motion/material settings; separately evaluate whether runtime velocities need persistence.
- Define a SceneSerializer reflection/metadata contract for custom ECS components.
- Complete tests for scene persistence, renderer resource ownership, resize/DPI, and World lifecycle.

### 2. Improve 2D and 3D visual workflows

- Extend the 2D texture/sprite foundation with batching, sprite sheets/animation, and more image importers.
- Develop 3D materials, textures, and indexed geometry.
- Extend reliable loading/reopening workflows for 2D/3D assets and safe GPU-resource cleanup.
- Measure frame interpolation, visibility/culling, and large-scene performance.

### 3. Mature the editor and content-authoring tools

- Add viewport camera interaction, selection tools, and broader Transform/render editing.
- Build an asset catalog with asset inspection and scene placement workflows.
- Improve undo/redo, shortcuts, panel usability, and editor automation tests.

### 4. Prepare Lua scripting for game development

- Add script component/instance lifecycle and controlled World integration.
- Add game callbacks such as `OnCreate`, `OnUpdate`, and `OnDestroy`.
- Design safe/deferred handling of structural ECS changes requested by scripts.
- Define and test the supported common script API across LuaJIT and Lua 5.4.
- Measure memory usage, error reporting, and script execution budgets before addressing them.

### 5. Engine infrastructure and platform scope

- Mature module APIs, lifecycle rules, and examples.
- Maintain Debug/Release configurations and automated tests.
- Plan non-Windows support as a separate compatibility and validation phase.
- Improve memory, loading, and rendering bottlenecks based on measurements.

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
