# Editor integration foundation

This note describes runtime contracts prepared before the editor application and the remaining integration gates. Stratium is in early development: it has both 2D and 3D foundations, but the workflows are not at feature parity.

## Runtime integration points

- `Engine::PollEvents(callback)` forwards SDL events to an SDL3 platform backend. `SetPaused(true)` stops game updates and Physics stepping while rendering can continue.
- For 3D, use `PerspectiveCamera::BuildViewProjection()` and `Engine::BeginFrame(view_projection, viewport)`; for 2D, use `OrthographicCamera::BuildViewProjection()` and `Engine::BeginFrame2D(view_projection, viewport)`. Viewport coordinates are drawable pixels.
- 3D `MeshRender` and 2D `MeshRender2D` provide World/Transform-based drawing. 2D renderables draw in ascending `layer` order. GPU mesh resources are owned by Renderer; `MeshHandle` values are not serialized.
- `Renderer::RenderOverlay()` provides a callback seam for UI drawing on the active SDL_GPU render pass. `GetNativeWindow()`, `GetNativeDevice()`, and `GetSwapchainFormat()` can initialize a backend.
- Engine owns the AssetManager instance; the application must explicitly initialize the project asset root.

## Scene persistence v2

SceneSerializer v2 stores entity names, local Transforms, parent links, 2D/3D renderable asset IDs, visibility, and 2D layer values. GPU handles are process-local and are not written to disk. After loading, the editor must resolve asset IDs using its asset catalog, create new GPU meshes, and bind the resulting handles to `MeshRender`/`MeshRender2D`. Transform-only v1 files remain readable.

`RigidBody`, `RigidBody2D`, and custom ECS component pools are still unsupported; serialization reports these rather than silently dropping data. Physics persistence is out of scope for the first editor phase. Deserialization parses and validates input and prepares a replacement World in a staging Registry before replacing the current World. Having 2D/3D asset references in a scene does not mean the engine automatically resolves them through an asset catalog or Renderer.

## Remaining gates for the editor MVP

1. Pin a Dear ImGui version and integrate its SDL3 platform and SDL_GPU renderer backends in a separate Windows Editor target.
2. Verify actual ImGui rendering in the active SDL_GPU render pass, including event forwarding, viewport interaction, resize, high DPI, and clean shutdown.
3. Test editor 2D/3D viewport selection, asset-ID-to-GPU-mesh resolution, and missing/invalid asset errors.
4. Run Debug/Release and CTest, plus 2D/3D renderer, Physics, and GUI smoke checks.

Texture/sprite drawing, batching, Physics component persistence, advanced asset import, and hot reload remain out of scope and should be introduced in separate phases.
