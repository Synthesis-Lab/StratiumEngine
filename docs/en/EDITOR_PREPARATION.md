# Editor integration and initial increment

Stratium is in early development; the 2D and 3D workflows are not at feature parity. The Dear ImGui editor is a separate `StratiumEngine.Editor` target and is enabled by default, so it appears in CLion's CMake targets. Reload the CLion CMake profile after making changes.

## Current editor features

- Dockable Hierarchy, Inspector, Scene, Content Browser, Lua, and Output panels; a centralized sRGB palette, dark/light/device theme preference, and panel layout are stored in the user preferences directory. Device theme changes are tracked while the editor runs.
- Create/delete/select ECS entities; edit names, parents, Transforms, and supported mesh-render components.
- Scene undo/redo is available from the `Edit` menu, toolbar, `Ctrl+Z`, and `Ctrl+Y`; Inspector edits and gizmo drags are grouped into single actions. History resets on new/load, is disabled for scenes with Physics bodies or non-serializable custom ECS components, and is bounded to 64 actions, 64 MiB per snapshot, and 128 MiB of stored history.
- Duplicate entities from the Hierarchy context menu or with `Ctrl+D`; press `Delete` to remove the selection. Transforms and supported 2D/3D render components are copied; entities with Physics bodies are rejected until safe Physics duplication is supported.
- When creating or loading a scene with unsaved edits, choose to save, discard, or cancel. Saving/loading and creating scenes are disabled while simulation is running.
- Create built-in 2D quads and 3D cubes from the Content Browser; the default `scenes/main.stratium` scene is loaded and primitive GPU handles are re-bound. The project startup scene is stored in `.stratium/project.ini`.
- The Content Browser lists the project `assets` folder and opens the selected asset or project in external VS Code through the `vscode://` protocol. There is no embedded code editor; VS Code and its URL handler must be installed.
- The versioned `EditorAssetCatalog` at `.stratium/asset_catalog.v1` preserves asset-root-relative path IDs and deterministically records type, size, and last-write time. **Refresh Asset Catalog** reports added, modified, and removed files; unsupported files remain cataloged. The Asset Inspector reports PNG dimensions and CPU-side GLB import validation. GUID migration, import settings, and hot reload are out of scope.
- Select `View > Scene Anti-Aliasing` to choose `1x (Off)`, `2x`, `4x`, or `8x (Max)` for the Scene. The Renderer checks GPU support for both color and depth formats and disables unsupported options. The choice is stored in `msaa.ini` under the user preferences directory. MSAA color/depth targets are recreated on window-size changes, Scene color resolves to the swapchain, and the ImGui overlay renders in a single-sample swapchain pass.
- The editor initializes the Engine `AssetManager` with the project `assets` root. The mesh catalog contains stable IDs for the built-in 2D Quad and 3D Cube, which are resolved to fresh GPU mesh handles after scene load. Unresolved mesh references are listed in the Content Browser and Scene view; only those meshes are skipped while resolved assets continue rendering.
- Scene viewport picking uses camera rays against mesh bounds; 3D selects the nearest hit, while 2D selects the visible sprite on the highest drawn layer. `W` selects Move, `E` Rotate, and `R` Scale; gizmo drags are enabled only while simulation is paused. When enabled, snap uses consistent steps for movement, scaling, and placement. Content Browser assets use viewport camera rays to intersect 2D/3D placement planes; invalid rays or intersections are rejected.
- Drag `.glb` files from the Content Browser into the 3D Scene viewport. The glTF 2.0 importer supports static triangle, triangle-strip, and triangle-fan geometry, node transforms, base-color factors, and embedded PNG base-color textures using `TEXCOORD_0`; `MASK` alpha cutoff is applied. `BLEND` materials use alpha blending and render after opaque geometry, sorted back-to-front by mesh-origin depth; intersecting meshes and triangles within one mesh are not sorted. Imports are limited to 256 MiB. GPU mesh/texture handles are not serialized; resources are rebuilt through the AssetManager from stable asset IDs when the scene is reopened.
- PNG type, byte size, and resolution are shown in the Content Browser's Asset Inspector. Drag PNGs into the 2D Scene viewport to create sprites at the cursor's world position, or use **Create Sprite from Selected PNG** to place the selected PNG at the camera center. Textures load through `AssetManager` and GPU handles are cached for the editor lifetime. The Inspector edits sprite tint and layer.
- Scene paths are project-root-relative `.stratium` files. Saved scenes under `scenes` appear in the Content Browser; loading, saving, or creating a unique new scene updates the project's startup-scene setting. Saving creates missing directories and atomically writes the scene.
- `AssetManager::Write()` atomically persists files inside the asset root. Use **Create Lua Script** in the Content Browser to create a file under `assets` and open it in VS Code; run the selected `.lua` through **Run Selected Lua** while simulation is paused (1 MiB limit).
- `resources/StratiumIcon.png` is used for the SDL window icon, with an ICO generated from the same artwork embedded as the Windows application resource.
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

## Scene persistence v4

SceneSerializer v4 stores entity names, local Transforms, parent links, 2D/3D renderable asset IDs, visibility/layer values, 2D sprite paths/tints, and 2D/3D Physics shape, motion, collider, and material settings. Runtime Physics handles and velocities are not persisted; bodies are recreated from the loaded Transforms. GPU handles are not written to disk. v1-v3 scenes remain readable.

Physics bodies require root Transforms. Deserialization validates input and builds Physics bodies in a staging World before replacing the current World; invalid scenes preserve existing ECS entities and Physics bodies. Physics settings serialize, but custom ECS component pools remain unsupported and are reported as errors.

## Limitations and next gates

1. The palette currently uses fixed sRGB tokens and built-in dark/light/system themes; user-defined palettes and theme customization are not available.
2. Add plane constraints to gizmos and GUI automation for viewport interactions.
3. Add glTF material textures, normal/roughness/metallic channels, skinning, and animation to the Renderer/import pipeline.
4. Define a suitable reflection/metadata contract for custom ECS components; the current serializer rejects these component pools.
5. Design Lua Script component lifecycle, script-file editing/hot reload, and safe deferred ECS changes.
6. Run Debug/Release and CTest, plus 2D/3D renderer, Physics, and GUI smoke checks.

Play snapshots use SceneSerializer, including Physics settings; Play is rejected for scenes with custom ECS components and reports the unsupported data. Physics velocities are not stored in scene files. GLB import is limited to static geometry and embedded PNG base-color textures with `TEXCOORD_0` and `OPAQUE`/`MASK`/basic `BLEND` materials; JPEG/external images, texture transforms/sampler overrides, normal/PBR lighting, animation/skinning, and external URI buffers are unsupported. Models remain unlit, matching the current Renderer; transparent sorting is per mesh origin. Asset IDs remain file-path-based; GUID migration, import settings, and hot reload remain future work. Batching, sprite sheets/animation, and Lua scene lifecycle are also out of scope for this increment.
