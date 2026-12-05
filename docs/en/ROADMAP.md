# Stratium Engine roadmap

Stratium Engine is a modular C++20 3D game engine focused on strategy and real-time strategy games. This roadmap summarizes the current foundations and future development goals. The order indicates current priorities, not guaranteed delivery dates; scope and priorities may change.

## Completed foundations

- **Core and World:** Engine lifecycle, ECS Registry ownership, and entity management.
- **Transforms:** Local/world transforms, parent-child hierarchies, and world-matrix updates.
- **Timing:** Fixed timestep, frame-delta clamping, fixed/update callbacks, and Physics stepping.
- **Graphics:** Initial SDL_GPU 3D mesh drawing and synchronization of World `MeshRender` components.
- **Physics:** Jolt integration and synchronization of static, dynamic, and kinematic bodies with Transforms.
- **Initial 2D foundation:** An SDL_GPU Vulkan 2D mesh pipeline with color/alpha support, a fixed-step Box2D world, and dynamic body-to-Transform synchronization.
- **Audio and Input:** Audio playback with miniaudio; keyboard, mouse, and event processing with SDL3.
- **Initial asset infrastructure:** Root-restricted file loading, in-memory cache, and generation-checked handles.
- **Initial scripting infrastructure:** LuaJIT/Lua 5.4 runtime selection through sol2, basic World/Transform bindings, and restricted standard-library access.
- **Editor runtime preparation:** named entities, versioned Transform/hierarchy scenes, Engine Play/Pause, viewport-aware camera/mesh rendering, an SDL_GPU overlay integration seam, and Engine-owned AssetManager lifecycle.

These are initial usable building blocks, not a claim that the engine is a complete game/editor workflow or production-ready.

## Next development goals

### 1. Integrate asset management into engine workflows

- Make the Asset Manager accessible through the Engine/application lifecycle.
- Define asset identity, type, and lifecycle rules; extend error reporting and test coverage.
- Define loading and release of Graphics textures, shaders, and meshes.
- Connect Audio resources to asset management.
- Evaluate streaming and asynchronous loading based on content size and use cases.

### 2. Improve the visual workflow

- Add camera and view/projection matrices.
- Connect mesh data, materials, and textures to renderer resources.
- Define ownership and cleanup rules for asset and renderer resources.
- Evaluate frame interpolation and visibility/culling needs.
- Add 2D textures/sprites, batching, and camera support on top of the initial pipeline.

### 3. Prepare Lua scripting for game development

- Add script component/instance lifecycle and controlled World integration.
- Add game callbacks such as `OnCreate`, `OnUpdate`, and `OnDestroy`.
- Design safe/deferred handling of structural ECS changes requested by scripts.
- Define and test the supported common script API across LuaJIT and Lua 5.4.
- Measure memory usage, error reporting, and script execution budgets before addressing them.

### 4. Editor and content-authoring tools

- Create a Dear ImGui editor foundation.
- Edit the World/entity hierarchy and Transforms.
- Extend scene serialization beyond v1 for renderable asset references and Physics settings.
- Inspect assets and place them in scene content.
- Add basic run, pause, and error/output workflows.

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

Consoles, Web, DirectX, and Metal are outside the current target scope. Jolt will be used for 3D physics and Box2D for 2D; writing custom physics engines is not planned.

## Roadmap notes

- No delivery dates are guaranteed.
- Priorities may change as prototypes are completed and measured needs become clearer.
- A completed foundational module does not imply all production features for that module are finished.
