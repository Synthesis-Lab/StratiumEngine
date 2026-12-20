# Learning and user guide

**Language:** English · [Türkçe](tr/USER_GUIDE.md)

This guide introduces the engine's current API in small steps. In the examples, `engine` refers to an initialized `Stratium::Engine`. Windows is the initial development target. See [Building and testing](BUILDING.md) for setup instructions.

## 1. Modules and architecture

Engine modules are separate CMake targets under `modules/`:

| Module | Responsibility |
|---|---|
| Core | Engine lifecycle, World coordination, and timing |
| ECS | Generation-checked entities and sparse-set component pools |
| Graphics | 2D/3D mesh rendering with SDL_GPU over Vulkan |
| Input | SDL3 keyboard, mouse, and event queue |
| Physics | 3D rigid-body simulation with Jolt and 2D with Box2D |
| Audio | Sound loading and playback with miniaudio |
| Assets | Root-restricted file loading and in-memory cache |
| Scripting | LuaJIT or Lua 5.4 through sol2 |

In the build tree, modules are available as `Stratium::Core`, `Stratium::ECS`, `Stratium::Graphics`, `Stratium::Input`, `Stratium::Physics`, `Stratium::Audio`, `Stratium::Assets`, and `Stratium::Scripting`.

## 2. Engine and World

`Engine` provides a `World` instance. World manages entity lifecycle and Transform hierarchies. Use `World::GetRegistry()` for lower-level component insertion and queries.

```cpp
auto& world = engine.GetWorld();
const auto entity = world.CreateEntity();
world.AddTransform(entity).SetLocalPosition({1.0f, 2.0f, 3.0f});

const auto parent = world.CreateEntity();
world.AddTransform(parent).SetLocalPosition({5.0f, 0.0f, 0.0f});
if (!world.SetParent(entity, parent) || !world.UpdateTransforms()) {
    // Handle hierarchy errors.
}

const glm::mat4 world_matrix = world.TryGetTransform(entity)->GetWorldMatrix();
```

Entity handles use generation checks, so a deleted entity's old handle stays invalid even if its slot is reused. When a parent is deleted, its children become unparented and keep their local Transform values.

Create entities with names for a hierarchy panel, rename them with `World::SetEntityName()`, and enumerate live handles with `GetRegistry().GetAliveEntities()`. `World::Clear()` removes all entities and releases World-managed Physics bodies.

## 3. ECS

The ECS registry can also be used independently:

```cpp
#include "StratiumEngine/ECS/ECS.hpp"

struct Position {
    float x;
    float y;
    float z;
};

Stratium::ECS::Registry registry;
const auto entity = registry.CreateEntity();
registry.Emplace<Position>(entity, Position{1.0f, 2.0f, 3.0f});

registry.Each<Position>([](Stratium::ECS::Entity, Position& position) {
    position.x += 1.0f;
});
```

Changing entity or component structure inside an `Each` callback is rejected with `std::logic_error`; existing component data may be modified. A deferred command buffer is not available yet.

## 4. Engine loop and fixed timestep

`Engine::Tick()` measures elapsed time using the SDL performance counter. Tests or external clocks can pass elapsed time explicitly. Tick runs fixed updates and Physics steps, then the variable update callback and Transform matrix updates.

```cpp
Stratium::EngineTimingConfig timing_config;
timing_config.fixed_timestep = 1.0f / 60.0f;
timing_config.max_frame_delta = 0.25f;
timing_config.max_fixed_steps_per_frame = 8;

if (!engine.Initialize({}, timing_config)) {
    // Inspect engine.GetLastError().
}

Stratium::TickCallbacks callbacks;
callbacks.fixed_update = [](Stratium::World& world, float fixed_delta) {
    // Fixed-step game update.
};
callbacks.update = [](Stratium::World& world, float frame_delta) {
    // Per-frame variable-step update.
};

Stratium::EngineTiming timing;
if (!engine.Tick(callbacks, &timing)) {
    // Inspect engine.GetLastError().
}
```

Long frames are clamped by `max_frame_delta`, and the number of fixed steps is capped by `max_fixed_steps_per_frame`. `EngineTiming` reports dropped time and interpolation alpha. Do not separately call `StepPhysics()` when using `Tick()`. Alternatively, event handling, Physics, and frame begin/end can be controlled manually.

For editor event integration, `PollEvents(callback)` forwards SDL events to an application callback. `SetPaused(true)` stops fixed/update callbacks and Physics stepping while still allowing window rendering; resuming resets accumulated time to avoid catch-up.

## 5. Input

Call `PollEvents()` at the beginning of each frame to process the SDL3 event queue and update transient input state:

```cpp
engine.PollEvents();
if (engine.IsQuitRequested()) {
    // Exit the game loop.
}

const auto& input = engine.GetInput();
if (input.WasKeyPressed(SDL_SCANCODE_ESCAPE)) {
    // Escape was pressed this frame.
}
if (input.IsMouseButtonDown(SDL_BUTTON_LEFT)) {
    // The left mouse button is down.
}
```

Held-key state persists between frames; `WasKeyPressed` and `WasKeyReleased` are true only during the relevant frame. Input also includes mouse movement, wheel, text, and modifier state.

## 6. Graphics and the first 3D mesh

`Engine::Initialize()` initializes the renderer. Mesh vertices contain position and color; `DrawMesh()` accepts a model-view-projection matrix:

```cpp
#include "StratiumEngine/Core/Core.hpp"

Stratium::Engine engine;
Stratium::Graphics::RendererConfig config;
if (!engine.Initialize(config)) {
    // Inspect engine.GetLastError().
}

const Stratium::Graphics::Vertex3D triangle[] = {
    {{-0.7f, -0.6f, 0.5f}, {1.0f, 0.1f, 0.1f}},
    {{ 0.7f, -0.6f, 0.5f}, {0.1f, 1.0f, 0.1f}},
    {{ 0.0f,  0.7f, 0.5f}, {0.1f, 0.1f, 1.0f}},
};
auto mesh = engine.GetRenderer().CreateMesh(triangle);
if (engine.BeginFrame() == Stratium::Graphics::FrameResult::Ready) {
    engine.GetRenderer().DrawMesh(mesh, glm::mat4(1.0f));
    engine.EndFrame();
}
engine.GetRenderer().DestroyMesh(mesh);
engine.Shutdown();
```

When a `Graphics::MeshRender` component is attached to an entity with a Transform, `Engine::BeginFrame()` automatically draws visible 3D meshes. Build a viewport-aware view-projection matrix with `Graphics::PerspectiveCamera::BuildViewProjection()` and use the `BeginFrame(view_projection, viewport)` overload. The camera system is foundational; materials and indexed geometry are not implemented yet. The component does not own the renderer's `MeshHandle`; deleting the entity does not release the GPU resource. Release the mesh outside a frame with `Renderer::DestroyMesh()`.

The perspective 3D validation example is the `StratiumEngine.3D.Demo` target. It verifies the Vulkan backend, sets up camera matrices in the application, draws a rotating colored cube via `DrawMesh()`, and renders an ECS triangle through the automatic `MeshRender` path. See [Building and testing](BUILDING.md) for run commands.

`MeshHandle` is generation-checked and non-owning ECS references can be checked with `Renderer::IsMeshValid()`. Renderer owns mesh resources; `DestroyMesh()` cannot be called during a frame. `MeshRender` does not own its handle.

`Graphics::PerspectiveCamera::BuildViewProjection()` derives aspect ratio from drawable-pixel viewport dimensions. For editor-style rendering, `Engine::BeginFrame(view_projection, viewport)` draws visible ECS meshes into that drawable-pixel viewport. `Renderer::RenderOverlay()` invokes an overlay backend such as Dear ImGui on the active SDL_GPU render pass; `PollEvents(callback)`, `GetNativeWindow()`, `GetNativeDevice()`, and `GetSwapchainFormat()` provide integration points. SDL GPU command-buffer/render-pass pointers are valid only during the callback and active frame. See [Editor integration foundation](EDITOR_PREPARATION.md) for call order and high-DPI notes.

### 2D pipeline

The SDL_GPU renderer also provides a 2D pipeline on the Vulkan backend, with alpha blending and depth testing disabled. Create 2D meshes from `Vertex2D` data outside a frame; vertex colors are RGBA. Use `DrawMesh2D()` for individual draws or attach `MeshRender2D` to World entities for layered ECS rendering. `Engine::BeginFrame2D(view_projection, viewport)` updates Transforms and draws visible 2D entities in layer order. `OrthographicCamera` builds a view-projection matrix from pixel-space camera bounds while preserving the viewport aspect ratio:

```cpp
#include <glm/ext/matrix_clip_space.hpp>

const Stratium::Graphics::Vertex2D triangle_2d[] = {
    {{100.0f, 100.0f}, {1.0f, 0.1f, 0.1f, 1.0f}},
    {{220.0f, 100.0f}, {0.1f, 1.0f, 0.1f, 1.0f}},
    {{160.0f, 220.0f}, {0.1f, 0.1f, 1.0f, 0.7f}},
};
auto mesh_2d = engine.GetRenderer().CreateMesh2D(triangle_2d);
auto& world = engine.GetWorld();
const auto entity_2d = world.CreateEntity("Colored triangle");
world.AddTransform(entity_2d).SetLocalPosition({160.0f, 160.0f, 0.0f});
world.GetRegistry().Emplace<Stratium::Graphics::MeshRender2D>(
    entity_2d, Stratium::Graphics::MeshRender2D{mesh_2d, 0, true});

Stratium::Graphics::OrthographicCamera camera_2d;
camera_2d.right = static_cast<float>(window_width);
camera_2d.bottom = static_cast<float>(window_height);
glm::mat4 view_projection{1.0f};
if (!camera_2d.BuildViewProjection(window_width, window_height, view_projection)) {
    // Handle invalid viewport or camera settings.
}

if (engine.BeginFrame2D(
        view_projection,
        {0.0f, 0.0f, static_cast<float>(window_width),
         static_cast<float>(window_height)}) == Stratium::Graphics::FrameResult::Ready) {
    engine.EndFrame();
}
engine.GetRenderer().DestroyMesh(mesh_2d);
```

Use separate `BeginFrame2D()` and 3D `BeginFrame()` paths; each frame uses one projection/viewport mode. `MeshRender2D::layer` orders draws from lower to higher values. The 2D renderer supports RGBA8, PNG/JPEG/JPG, and limited KTX2 textures, vertex UVs, and sprite tint/alpha. SceneSerializer writes JSON schema v1 and continues reading legacy text scenes v1–6; its internal serializer version 7 persists scene type, Camera, Light, and Sprite Sheet metadata/playback state. Runtime Physics velocities/handles and GPU handles are not persisted. Project files, the Asset Catalog, and user preferences also use JSON/TOML formats.

In the Editor, select a supported image under `assets` in the File System panel and create a sprite, or drag the image into the 2D Scene viewport. The Editor loads it through `AssetManager`, caches the GPU texture for its lifetime, and assigns it to a new 2D Quad. Layer and tint can be edited in the Inspector. KTX2 supports single-layer 2D RGBA8 UNORM/SRGB and the base mip; Basis/supercompressed and GPU block-compressed formats are unsupported. PNG Sprite Sheet grid metadata and frame playback are supported; named regions, padding/spacing, metadata hot reload, and batching remain out of scope.

The File System recognizes WAV and OGG Vorbis files. The Audio panel previews these assets and exposes volume control. Preview sounds are released when stopped or when the Editor shuts down.

If `glslc` is available, GLSL shaders are compiled to SPIR-V during the build; otherwise, precompiled shaders from the repository are used. See [Building and testing](BUILDING.md).

`StratiumEngine.2D.Renderer.Demo` demonstrates the basic 2D renderer without Box2D: colored triangles and rectangles, alpha blending, draw ordering, and Transform-based animation. It runs in a Vulkan window and accepts `--frames=120` for a bounded smoke run.

## 7. 3D Physics

The Physics module uses Jolt Physics. This example creates a standalone dynamic box and steps the simulation manually:

```cpp
Stratium::Physics::BodySettings body_settings;
body_settings.shape = Stratium::Physics::ShapeType::Box;
body_settings.motion = Stratium::Physics::BodyMotion::Dynamic;
body_settings.position = {0.0f, 4.0f, 0.0f};
body_settings.half_extents = {0.5f, 0.5f, 0.5f};
const auto body = engine.GetPhysics().CreateBody(body_settings);

engine.StepPhysics(delta_seconds);
if (const auto state = engine.GetPhysics().GetBodyState(body)) {
    const glm::vec3 position = state->position;
}
```

To attach a body to an entity, add a Transform and use the World API:

```cpp
const auto entity = engine.GetWorld().CreateEntity();
engine.GetWorld().AddTransform(entity).SetLocalPosition({0.0f, 4.0f, 0.0f});

Stratium::Physics::BodySettings body_settings;
body_settings.motion = Stratium::Physics::BodyMotion::Dynamic;
const auto* body = engine.GetWorld().AddRigidBody(entity, body_settings);
if (!body) {
    // Inspect the World/Engine error.
}

engine.StepPhysics(1.0f / 60.0f);
const auto position = engine.GetWorld().TryGetTransform(entity)->GetLocalPosition();

engine.GetWorld().DestroyEntity(entity); // The attached body is released too.
```

Physics updates the Transform position/rotation for dynamic bodies. For static and kinematic bodies, Transform is copied to Physics before each fixed step. Physics bodies must be root entities in the Transform hierarchy. Collider scale is not automatically derived from Transform scale. Use `World::RemoveRigidBody()`; directly removing the component through the registry will not clean up the Physics resource.

The runnable 3D physics example is the `StratiumEngine.3D.Physics.Demo` target. It drops box and sphere rigid bodies onto a static floor using Jolt; World copies dynamic body positions and rotations to ECS Transforms, which the example uses to render the perspective scene. It verifies the Vulkan backend and, with `--frames=120`, checks that physics advanced and Transforms stayed synchronized.

## 8. 2D Physics (Box2D)

`Physics2DWorld` is the Box2D-backed 2D body world. `Engine` initializes it automatically; bodies added through `World` are synchronized automatically during `Tick()`/`StepPhysics()`. 2D coordinates are in meters and angles are in radians:

```cpp
auto& world = engine.GetWorld();
const auto floor = world.CreateEntity();
world.AddTransform(floor).SetLocalPosition({0.0f, -1.0f, 0.0f});
Stratium::Physics::Body2DSettings floor_settings;
floor_settings.shape = Stratium::Physics::Shape2DType::Box;
floor_settings.motion = Stratium::Physics::Body2DMotion::Static;
floor_settings.half_extents = {10.0f, 0.5f};
if (!world.AddRigidBody2D(floor, floor_settings)) {
    // Inspect world.GetLastError().
}

const auto ball = world.CreateEntity();
world.AddTransform(ball).SetLocalPosition({0.0f, 3.0f, 0.0f});
Stratium::Physics::Body2DSettings ball_settings;
ball_settings.shape = Stratium::Physics::Shape2DType::Circle;
ball_settings.motion = Stratium::Physics::Body2DMotion::Dynamic;
ball_settings.radius = 0.5f;
if (!world.AddRigidBody2D(ball, ball_settings)) {
    // Inspect world.GetLastError().
}

engine.StepPhysics(1.0f / 60.0f);
const glm::vec3 synchronized_position = world.TryGetTransform(ball)->GetLocalPosition();
```

`World::AddRigidBody2D()` creates a Box2D body from the Transform's XY position and Z-axis rotation. Dynamic body XY position/rotation are written back to the Transform after each physics step; its Z position is preserved. Static and kinematic body Transforms are copied to Box2D before stepping. Bodies use generation-checked handles, may only be attached to root entities, and cannot coexist with a 3D `RigidBody` on the same entity. Destroying the entity or calling `World::RemoveRigidBody2D()` releases the body. `engine.GetPhysics2D()` provides lower-level Box2D state and force operations.

The runnable SDL_GPU/Vulkan window example is the `StratiumEngine.2D.Demo` target. Run it using the build guide; pass `--frames=120` to draw 120 frames and exit automatically.

## 9. Audio

The Audio module uses miniaudio. Sounds are decoded into memory by default; set `streaming=true` to stream them:

```cpp
const auto sound = engine.GetAudio().LoadSound("assets/audio/confirmation.wav");
if (sound) {
    engine.GetAudio().SetVolume(sound, 0.8f);
    engine.GetAudio().Play(sound);
}
```

`AudioEngine` also supports stopping and unloading sounds and controlling master volume. `Engine::Initialize()` initializes the audio device, and `Engine::Shutdown()` cleans up sounds and the device.

## 10. Assets

`AssetManager` loads text or binary files under a configured asset root and can create or replace persistent assets with `Write()` using atomic file replacement while keeping writes inside that root. Loading the same normalized path again returns the cached handle and acquires another reference:

```cpp
#include "StratiumEngine/Assets/AssetManager.hpp"

Stratium::Assets::AssetManager assets;
if (!assets.Initialize({"assets"})) {
    // Inspect assets.GetLastError().
}

const auto script = assets.Load("scripts/startup.lua");
if (!script) {
    // The file is missing or the path escapes the root.
}
else if (const auto* data = assets.Get(script)) {
    const std::string_view source = data->GetText();
    const std::span<const std::byte> bytes = data->GetBytes();
}

if (script) {
    assets.Unload(script);
}
assets.Shutdown();
```

Absolute paths, `..` components, and symlinks resolving outside the root are rejected. Content is released when its final reference is unloaded; reusing a slot advances its generation and invalidates the old handle. Files are currently loaded fully into memory. `Engine` owns an AssetManager and shuts it down with the Engine; explicitly initialize the project asset root using `engine.GetAssets().Initialize(config)`. GPU/Audio importers, streaming, and asynchronous loading are not implemented yet.

`Write(relative_path, content)` atomically persists an asset under the root, rejects invalid or escaping paths, and refreshes cached contents for that path without invalidating existing handles. This API persists file-based asset contents, not serialized ECS/Renderer objects.

`SceneSerializer` writes JSON schema v1; internal scene serializer version 7 stores entity names, Transform/hierarchy, render asset references, Physics settings, Lua Script, scene type, Camera, Light, and Sprite Sheet metadata/playback state. Legacy scene versions 1–6 remain readable. Runtime handles and Physics velocities are not persisted; Physics bodies are recreated from saved Transforms. A scene can contain either 2D or 3D renderables, not both. Every entity must have a Transform. Custom ECS component pools are unsupported; serialization reports them rather than silently dropping them.

For general game data, `JsonDataSerializer` stores an arbitrary payload in a JSON envelope with the `stratium.data` format identifier and schema version 1. The payload may be an object, array, or scalar. Malformed documents and unsupported versions fail deserialization without modifying the existing output value:

```cpp
nlohmann::json data{{"level", 3}, {"unlocked", nlohmann::json::array({"forest"})}};
std::string document;
std::string error;
if (!Stratium::JsonDataSerializer::Serialize(data, document, error)) {
    // Report the serialization error.
}

nlohmann::json loaded;
if (!Stratium::JsonDataSerializer::Deserialize(document, loaded, error)) {
    // Report the parse or schema validation error.
}
```

## 11. Lua scripting

`ScriptEngine` runs the selected Lua runtime through sol2. The console and entity Lua Script components share an allowlisted API:

```cpp
#include "StratiumEngine/Scripting/ScriptEngine.hpp"

Stratium::Scripting::ScriptEngine scripts;
if (!scripts.Initialize(engine.GetWorld())) {
    // Inspect scripts.GetLastError().
}

if (!scripts.Execute(R"(
    local Stratium = require("stratium")
    local entity = Stratium.Entity.create("Example")
    Stratium.Transform.set_position(
        entity, Stratium.Math.vec3(1.0, 2.0, 3.0))
)", "startup")) {
    // GetLastError() includes the Lua error and chunk name.
}
```

In the Editor Inspector, add the selected `.lua` asset to an entity; its enabled state and asset reference are stored in scene version 6. Play creates a separate global environment for each entity. `on_start(self)` runs once, `on_tick(self, dt)` runs on each fixed simulation step, `on_update(self, dt)` runs each frame, and `on_destroy(self)` runs when the instance stops. Components added/enabled or reassigned during Play are synchronized: the old instance receives `on_destroy` before the replacement receives `on_start`. Script file changes are hot-reloaded during Play. Optional `on_save(self)` can return a table for state migration to `on_reload(self, state)`; without `on_reload`, the replacement script starts through `on_start`. See the dedicated [Lua guide](LUA_GUIDE.md).

Recommended script template:

```lua
local Stratium = require("stratium")

function on_start(self)
end

function on_tick(self, dt)
end

function on_update(self, dt)
end
```

`stratium.core` exposes play state and entity count; `stratium.ecs` provides entity names, lookup, parent relationships, and Transform presence; `stratium.entity`, `stratium.transform`, and `stratium.math` provide entity, Transform, and vector operations. `stratium.input` queries keyboard, mouse, text, and modifier state. `stratium.audio` can play/stop project WAV/OGG assets and adjust volume; failed operations return `(false, error)`. `stratium.physics` exposes body-state and 2D/3D raycast queries, plus the `on_collision(self, event)` callback. The event table contains `type` (`"begin"`/`"end"`), `dimension` (`"2d"`/`"3d"`), and the `other` entity. Lua cannot create or modify Physics bodies.

`stratium.assets.read_text(asset_id)` reads only `.json`, `.toml`, `.txt`, and `.csv` files under `assets/`, with a 1 MiB limit, and returns `(text, error)`. `stratium.graphics` only exposes the `is_available()` query; it does not expose render resources. Other modules, including `stratium.editor`, are not allowlisted. `require` only loads `stratium`, `stratium.core`, `stratium.ecs`, `stratium.entity`, `stratium.transform`, `stratium.math`, `stratium.input`, `stratium.audio`, `stratium.physics`, `stratium.assets`, and `stratium.graphics`. The root `stratium` table also exposes these modules as subtables.

Script loading and each callback have a 200,000 Lua instruction budget; script files are limited to 1 MiB. Each `ScriptEngine` VM also has a shared 64 MiB Lua heap quota across all entity scripts; native C++/Audio/Assets allocations are outside this quota. LuaJIT FFI, `io`, `os`, `debug`, `package`, `dofile`, `loadfile`, and dynamic `load` are unavailable. Neither the instruction budget nor the heap quota is a security sandbox; run trusted scripts only. Runtime load, callback, and hot-reload errors include asset/entity/callback context in Editor Output and Inspector. The bound `World` must outlive the `ScriptEngine`.

`STRATIUM_LUA_BACKEND` accepts `AUTO`, `LUAJIT`, or `LUA54`. `AUTO` selects LuaJIT 2.1 when the required MinGW tools and POSIX shell are available, and Lua 5.4.8 otherwise. LuaJIT currently requires MinGW and `lua51.dll` beside the application. See [Building and testing](BUILDING.md).

## Next steps

Current limitations and planned work are tracked in the [roadmap](ROADMAP.md).
