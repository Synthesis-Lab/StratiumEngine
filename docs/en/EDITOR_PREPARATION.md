# Editor integration foundation

This note records the runtime contracts prepared for the first Dear ImGui editor slice. The editor itself is not part of this change.

## Intended first slice

- Windows desktop application using SDL3.
- Dear ImGui with its SDL3 platform backend and SDL_GPU3 renderer backend, drawing into Stratium's active SDL_GPU render pass.
- A 3D scene viewport, entity hierarchy, Transform inspector, Play/Pause, versioned scene save/load, and an error/output panel.
- The viewport is a rectangle in the editor window's swapchain. Textures, sprite import, play-in-separate-process, and hot reload remain out of scope.

Keep Dear ImGui and its backends in the editor target, not in Core. Pin one upstream Dear ImGui release when adding that target. The SDL_GPU3 backend needs the native SDL window/device and swapchain color format, and renders using the command buffer/render pass supplied by Renderer.

## Runtime integration order

1. Call `Engine::Initialize()`.
2. Forward each SDL event from `Engine::PollEvents(callback)` to the ImGui SDL3 platform backend.
3. Use `Engine::Tick()` while playing. `Engine::SetPaused(true)` stops callbacks and Physics stepping while the window continues rendering; unpausing resets the fixed-step accumulator to avoid catch-up.
4. Compute a view-projection matrix with `Graphics::PerspectiveCamera::BuildViewProjection()` using the viewport's drawable-pixel dimensions.
5. Call `Engine::BeginFrame(view_projection, viewport_pixels)`. This updates Transforms and draws visible 3D `MeshRender` entities through the viewport rectangle.
6. Draw editor-owned 2D overlays if needed. Call `Renderer::ResetViewport()` before ImGui rendering, then `Renderer::RenderOverlay(callback)` to draw UI in the same pass.
7. Call `Engine::EndFrame()`.

The viewport rectangle uses drawable pixels, not logical SDL window coordinates. Use `Renderer::GetDrawableSize()` and account for display scale when converting ImGui coordinates. `GetNativeWindow()`, `GetNativeDevice()`, and `GetSwapchainFormat()` supply the SDL_GPU3 backend initialization context. The callback must not retain Renderer-owned command-buffer or render-pass pointers past the active frame.

## Ownership and scene rules

- `Engine` owns an `Assets::AssetManager` and shuts it down with the Engine. Initialize it explicitly with the selected project asset root through `engine.GetAssets().Initialize(config)`; assets are not silently loaded from the process working directory.
- Renderer owns GPU meshes. `MeshHandle` is generation-checked; use `IsMeshValid()` before using non-owning ECS references and call `DestroyMesh()` outside an active frame. `MeshRender` does not own its mesh.
- `World::CreateEntity(name)`, `SetEntityName()`, `GetEntityName()`, and `GetRegistry().GetAliveEntities()` provide hierarchy-panel data. `World::Clear()` releases World-managed Physics bodies before clearing entities.
- Scene format v1 stores entity names, local Transform position/rotation/scale, and parent links. It has a magic identifier, version, bounded entity count, and explicit parse/version/cycle errors. Loading validates the complete document before replacing the World.
- Scene v1 intentionally rejects `RigidBody`, `RigidBody2D`, and `MeshRender`: runtime Physics state and raw GPU handles are not stable scene identifiers. Save reports these unsupported components instead of dropping them. A later scene version should refer to serialized asset IDs and body settings, never process-local handles.
- Scene v1 also rejects unknown/custom ECS component pools instead of silently omitting application data. Every serialized entity must have a Transform.

## Validation boundary

`StratiumEngine.Core.Scene.Tests` covers scene round-trips, names, transforms, hierarchy, invalid versions, cycles, and unsupported components. `StratiumEngine.Graphics.Camera.Tests` covers camera projection and invalid viewport/camera inputs. The 3D renderer demo exercises camera-aware `Engine::BeginFrame`, viewport rendering, and the same-pass overlay callback on Vulkan.

This is an editor-ready runtime seam, not a complete embedded viewport proof: Dear ImGui has not yet been added, and the scene format does not yet serialize renderable asset references or Physics components. Those are explicit next-phase work, not silently supported behavior.
