# Editor integration and initial increment

Stratium is in early development; the 2D and 3D workflows are not at feature parity. The Dear ImGui editor is a separate `StratiumEngine.Editor` target and is enabled by default, so it appears in CLion's CMake targets. Reload the CLion CMake profile after making changes.

## Current editor features

- Dockable Hierarchy, Inspector, Scene, Content Browser, Lua, and Output panels; dark/light themes and panel layout are stored in the user preferences directory.
- Create/delete/select ECS entities; edit names, parents, Transforms, and supported mesh-render components.
- Create built-in 2D quads and 3D cubes from the Content Browser; an existing `scene.stratium` is loaded on startup and primitive GPU handles are re-bound.
- 2D/3D camera-projected scene view, Ctrl+S/Ctrl+O save/load, and Engine Play/Pause.
- Frame the selected entity with F; 2D middle-drag pan/wheel zoom; 3D right-drag orbit, middle-drag pan, and wheel zoom.
- Lua console using the existing `ScriptEngine` World API. Lua execution is available while simulation is paused; scripts are not scene components and have no lifecycle.
- Event, renderer, and UI integration live in a separate editor module; the runtime does not depend on Dear ImGui.

## Runtime integration points

- `Engine::PollEvents(callback)` forwards SDL events to an SDL3 platform backend. `SetPaused(true)` stops game updates and Physics stepping while rendering can continue.
- For 3D, use `PerspectiveCamera::BuildViewProjection()` and `Engine::BeginFrame(view_projection, viewport)`; for 2D, use `OrthographicCamera::BuildViewProjection()` and `Engine::BeginFrame2D(view_projection, viewport)`. Viewport coordinates are drawable pixels.
- 3D `MeshRender` and 2D `MeshRender2D` provide World/Transform-based drawing. 2D renderables draw in ascending `layer` order. GPU mesh resources are owned by Renderer; `MeshHandle` values are not serialized.
- `Renderer::RenderOverlay()` provides a callback seam for UI drawing on the active SDL_GPU render pass. `GetNativeWindow()`, `GetNativeDevice()`, and `GetSwapchainFormat()` can initialize a backend.
- Engine owns the AssetManager instance; the application must explicitly initialize the project asset root.

## Scene persistence v2

SceneSerializer v2 stores entity names, local Transforms, parent links, 2D/3D renderable asset IDs, visibility, and 2D layer values. GPU handles are process-local and are not written to disk. The editor resolves its built-in primitive IDs to new GPU meshes; other asset IDs are not supported until an asset catalog/import pipeline is available, and visible unresolved meshes pause viewport rendering. Transform-only v1 files remain readable.

`RigidBody`, `RigidBody2D`, and custom ECS component pools are still unsupported; serialization reports these rather than silently dropping data. Physics persistence is out of scope for the first editor phase. Deserialization parses and validates input and prepares a replacement World in a staging Registry before replacing the current World. Having 2D/3D asset references in a scene does not mean the engine automatically resolves them through an asset catalog or Renderer.

## Limitations and next gates

1. Add an asset catalog/import pipeline and asset-ID-to-GPU-mesh resolution; unresolved visible meshes currently pause the scene preview.
2. Improve viewport camera interaction, tools, asset drag-and-drop, and visual editing workflows.
3. Define Physics persistence and suitable reflection/metadata for all ECS components. The current serializer rejects scenes with Physics or custom components.
4. Add edit-scene snapshot/restore for Play mode; currently Play/Pause only pauses/resumes engine simulation and does not roll back runtime changes.
5. Design Lua Script component lifecycle, script-file editing/hot reload, and safe deferred ECS changes.
6. Run Debug/Release and CTest, plus 2D/3D renderer, Physics, and GUI smoke checks.

Texture/sprite drawing, batching, Physics component persistence, advanced asset import, and hot reload remain out of scope and should be introduced in separate phases.
