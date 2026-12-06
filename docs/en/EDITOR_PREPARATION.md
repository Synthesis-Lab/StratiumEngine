# Editor integration and initial increment

Stratium is in early development; the 2D and 3D workflows are not at feature parity. The Dear ImGui editor is a separate `StratiumEngine.Editor` target and is enabled by default, so it appears in CLion's CMake targets. Reload the CLion CMake profile after making changes.

## Current editor features

- Dockable Hierarchy, Inspector, Scene, Content Browser, Lua, and Output panels; dark/light/device theme preference and panel layout are stored in the user preferences directory. Device theme changes are tracked while the editor runs.
- Create/delete/select ECS entities; edit names, parents, Transforms, and supported mesh-render components.
- Duplicate entities from the Hierarchy context menu or with `Ctrl+D`; press `Delete` to remove the selection. Transforms and supported 2D/3D render components are copied; entities with Physics bodies are rejected until safe Physics duplication is supported.
- When creating or loading a scene with unsaved edits, choose to save, discard, or cancel. Saving/loading and creating scenes are disabled while simulation is running.
- Create built-in 2D quads and 3D cubes from the Content Browser; the default `scenes/main.stratium` scene is loaded and primitive GPU handles are re-bound. The project startup scene is stored in `.stratium/project.ini`.
- The Content Browser lists the project `assets` folder and opens the selected asset or project in external VS Code through the `vscode://` protocol. There is no embedded code editor; VS Code and its URL handler must be installed.
- The editor initializes the Engine `AssetManager` with the project `assets` root. The mesh catalog contains stable IDs for the built-in 2D Quad and 3D Cube, which are resolved to fresh GPU mesh handles after scene load. Unresolved mesh references are listed in the Content Browser and Scene view; only those meshes are skipped while resolved assets continue rendering.
- Click renderable entities in the Scene viewport to select them. `W` selects Move, `E` Rotate, and `R` Scale; gizmo drags are enabled only while simulation is paused. Snap rounds movement and scale changes to fixed steps. Built-in mesh assets can be dragged from the Content Browser into the Scene; 2D meshes are placed at the cursor's world position and 3D meshes at the cursor ray's intersection with the ground plane.
- Select a PNG in the Content Browser and use **Create Sprite from Selected PNG** to create a static sprite; textures load through `AssetManager` and GPU handles are cached for the editor lifetime. The Inspector edits sprite tint and layer.
- Scene paths are project-root-relative `.stratium` files. Saved scenes under `scenes` appear in the Content Browser; loading, saving, or creating a unique new scene updates the project's startup-scene setting. Saving creates missing directories and atomically writes the scene.
- `AssetManager::Write()` atomically persists files inside the asset root. Use **Create Lua Script** in the Content Browser to create a file under `assets` and open it in VS Code; run the selected `.lua` through **Run Selected Lua** while simulation is paused (1 MiB limit).
- `assets/StratiumIcon.png` is used for the SDL window icon, with an ICO generated from the same artwork embedded as the Windows application resource.
- 2D/3D camera-projected scene view, Ctrl+S/Ctrl+O save/load, and Play/Pause/Stop. Play snapshots the edit scene; Stop pauses simulation and restores that snapshot.
- Frame the selected entity with F; 2D middle-drag pan/wheel zoom; 3D right-drag orbit, middle-drag pan, and wheel zoom.
- Lua console and selected Lua asset execution use the existing `ScriptEngine` World API. Lua execution is available while simulation is paused; scripts are not scene components and have no lifecycle yet.
- Event, renderer, and UI integration live in a separate editor module; the runtime does not depend on Dear ImGui.

## Runtime integration points

- `Engine::PollEvents(callback)` forwards SDL events to an SDL3 platform backend. `SetPaused(true)` stops game updates and Physics stepping while rendering can continue.
- For 3D, use `PerspectiveCamera::BuildViewProjection()` and `Engine::BeginFrame(view_projection, viewport)`; for 2D, use `OrthographicCamera::BuildViewProjection()` and `Engine::BeginFrame2D(view_projection, viewport)`. Viewport coordinates are drawable pixels.
- 3D `MeshRender` and 2D `MeshRender2D` provide World/Transform-based drawing. 2D renderables draw in ascending `layer` order. GPU mesh resources are owned by Renderer; `MeshHandle` values are not serialized.
- `Renderer::RenderOverlay()` provides a callback seam for UI drawing on the active SDL_GPU render pass. `GetNativeWindow()`, `GetNativeDevice()`, and `GetSwapchainFormat()` can initialize a backend.
- Engine owns the AssetManager instance; the editor initializes it with the project `assets` root. Other applications must configure their asset root explicitly.

## Scene persistence v3

SceneSerializer v3 stores entity names, local Transforms, parent links, 2D/3D renderable asset IDs, visibility, and 2D layer values; it also stores 2D sprite asset paths and tints. GPU handles are process-local and are not written to disk. The editor resolves supported built-in primitive IDs to new GPU meshes; other IDs are reported in the asset diagnostics and are not drawn. v1/v2 scenes remain readable.

`RigidBody`, `RigidBody2D`, and custom ECS component pools are still unsupported; serialization reports these rather than silently dropping data. Physics persistence is out of scope for the first editor phase. Deserialization parses and validates input and prepares a replacement World in a staging Registry before replacing the current World. Having 2D/3D asset references in a scene does not mean the engine automatically resolves them through an asset catalog or Renderer.

## Limitations and next gates

1. Extend asset import/metadata and asset-ID-to-GPU-mesh resolution beyond the built-in primitive catalog.
2. Viewport selection is center-point based and 3D placement targets the ground plane; improve hit testing, plane/axis constraints, and viewport automation.
3. Define Physics persistence and suitable reflection/metadata for all ECS components. The current serializer rejects scenes with Physics or custom components.
4. Design Lua Script component lifecycle, script-file editing/hot reload, and safe deferred ECS changes.
5. Run Debug/Release and CTest, plus 2D/3D renderer, Physics, and GUI smoke checks.

Play snapshots use the existing SceneSerializer; Play is rejected for scenes with Physics or custom components and reports the unsupported data. Asset persistence currently provides file-based writes and project/asset-root-restricted paths; metadata/GUID catalogs, import pipelines, and hot reload remain future work. Batching, sprite sheets/animation, Physics component persistence, and Lua scene lifecycle are also out of scope for this increment.
