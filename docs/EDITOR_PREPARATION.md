# Editor integration and current status

**Language:** English · [Türkçe](tr/EDITOR_PREPARATION.md)

Alpha is used through the Lua-first [Runtime/Framework](LUA_GUIDE.md), not through an Editor UI. This document records the separate Dear ImGui/SDL3/SDL_GPU Editor's architecture and existing integrations for maintenance reference. The Editor is excluded from standard Alpha configuration and frozen until Beta; `windows-editor-maintenance` is regression-only and does not authorize Editor changes. Windows is the official development and validation target. See the [Editor guide](EDITOR_GUIDE.md) only for the existing frozen workflows and the [roadmap](ROADMAP.md) for product priorities.

## Project hub and workspace

- The Editor opens at a project hub without loading a scene. The library supports project creation/import, display-name editing, search, sorting, favorites, recent projects, and bounded scans of user-selected directories.
- Removing a library entry does not delete project files. Import validates `.stratium/project.toml` and startup-scene paths; legacy `project.ini` is readable.
- New projects start with a 2D scene in `scenes/main.stratium` containing Camera/Light/Quad. **File > New Scene** creates a separate 2D or 3D scene: 2D Camera/Light/Quad or 3D Camera/Light/Cube.
- The window title is `Stratium Engine` without a project, or `<scene> - <project> - Stratium Engine` with one open.
- Scene editing and the Game runtime view are separate panels. During Play, Game uses the primary scene Camera's Transform and projection instead of the editor orbit camera.
- Separate panels include Hierarchy, Inspector, File System, Asset Inspector, Audio, Debugger, Scene, and Game. File System is confined to the project root.
- The View menu contains Stratium Dark/Light, UI Scale, Editor Font, and Scene MSAA settings. Scale changes rebuild the base ImGui style before applying the new scale, preventing cumulative reductions of `WindowBorderHoverPadding`.

## ECS and scene editing

- Hierarchy creates, selects, names, duplicates, parents, and deletes entities. Inspector edits Transform, renderable, Camera, Light, and Lua Script components.
- A scene stores its 2D/3D type. 2D and 3D renderable components cannot be mixed; primitive creation and model import validate scene type.
- The Scene view uses the editor camera; during Play, Game uses the scene's primary Camera. Camera values are editable in the Inspector.
- Light components store directional/point type, color, intensity, and enabled state. The renderer currently applies only the first enabled scene Light to 3D rendering.
- Undo/redo uses snapshot history. It is disabled for scenes with Physics bodies or unsupported component pools where safe restoration is not available.
- Play captures the edit-scene snapshot; Stop restores the edit scene, including scene type and dirty state.

## Asset and File System workflow

- `Editor::Initialize()` binds Engine `AssetManager` to the project `assets/` root. Asset IDs resolve from the project root; absolute paths, traversal, and symlinks resolving outside the root are rejected.
- `Stratium::FileSystem::file_system` confines listing, text read/write, directory creation, rename, and deletion to its configured project root.
- The asset catalog stores deterministic JSON metadata at `.stratium/asset_catalog.v1`. Import coverage is format-specific; the Inspector provides CPU validation and explicit unsupported/error diagnostics.
- GLB/OBJ 3D models can be added only to 3D scenes; sprites/images only to 2D scenes. GPU mesh/texture handles are not serialized and are rebuilt from asset IDs.
- WAV/OGG assets can be previewed in Audio. Lua scripts live under `assets/`; see the [Lua guide](LUA_GUIDE.md).

## Persistence and compatibility

- Project settings live in `.stratium/project.toml`; Editor preferences live in `editor.toml` under the user preferences directory. The project library uses atomic JSON writes.
- SceneSerializer writes JSON schema v1; internal scene serializer version 7 stores scene type, Camera, Light, Transform/hierarchy, renderable asset IDs, Physics settings, Lua Script references, and Sprite Sheet metadata/playback state. Legacy versions 1–6 remain readable.
- Legacy scene versions 1–6 remain readable. Legacy scene type is inferred from renderables; ambiguous or mixed 2D/3D content is rejected. Runtime/GPU handles and Physics velocities are not persisted.
- Scene loading validates in a staging World; a failed document does not replace the active World. Unsupported custom ECS component pools fail explicitly.

## Renderer/runtime integration

- `Engine::PollEvents(callback)` forwards SDL events to the app/overlay layer. `Engine::SetPaused(true)` stops simulation and Physics steps while preserving rendering.
- Use `OrthographicCamera`/`Engine::BeginFrame2D` for 2D and `PerspectiveCamera`/`Engine::BeginFrame` for 3D. Editor viewport dimensions are in drawable pixels.
- The Renderer draws Scene geometry to the swapchain viewport; Dear ImGui renders in the post-resolve UI pass. Scene MSAA offers 1x/2x/4x/8x only when supported by the GPU.
- Runtime modules do not depend on Dear ImGui; the Editor application owns UI and project workflows.

## Validation and limitations

- Standard Alpha CTest covers runtime modules only. The `windows-editor-maintenance` preset enables the Editor CPU tests; SDL_GPU device tests are separate integration tests.
- The Editor is not production-ready and is fully frozen until Beta; no Alpha Editor source or feature changes are in scope. It is excluded from standard Alpha builds; the maintenance preset is regression-only. The initial reliability gate is Windows Debug/Release builds and registered CTest; GPU-required Editor integration tests are separate. Windows export and platform expansion require a post-gate decision; Linux/macOS support is not promised.
- Lua instruction/heap limits are resource limits, not a security sandbox; run trusted scripts only.
