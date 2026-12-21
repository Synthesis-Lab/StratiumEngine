# Stratium Engine Editor guide

**Language:** English · [Türkçe](tr/EDITOR_GUIDE.md)

This guide documents the Editor for historical reference. Its source and build targets are preserved on the `editor-dev` branch and are not part of `main`; the Editor remains frozen until Beta. It is not the Alpha workflow: use the Lua-first [Runtime/Framework](LUA_GUIDE.md) to create and run a project without an Editor UI or game-specific C++ host.

## Start a project

The Editor opens at the project hub rather than creating a scene automatically. Create a project or import an existing project directory containing `.stratium/project.toml` (legacy `project.ini` is also recognized). Removing a project from the hub removes only its library entry; project files are not deleted.

New projects start with a 2D scene containing **Camera**, **Light**, and **Quad** entities. Use **File > New Scene** or the **New Scene** toolbar button, then choose 2D or 3D before creating the scene. The 3D template contains **Camera**, **Light**, and **Cube**. Scene type is stored in the scene file, and 2D and 3D renderable components cannot be mixed in one scene.

## Workspace panels

| Panel | Purpose |
| --- | --- |
| **Scene** | Edit the selected 2D or 3D scene, select entities, place supported assets, and use transform tools. |
| **Game** | During Play, render the runtime scene through its primary camera. A primary camera is required. |
| **Hierarchy** | Create entities and scene-matching primitives, then select, duplicate, or delete entities. |
| **Inspector** | Edit entity names, Transform, render components, Camera, Light, and Lua Script settings. |
| **File System** | Browse and manage files under the project root, and inspect supported assets. Paths outside the project are rejected. |
| **Audio** | Preview supported WAV and OGG assets. |
| **Debugger** | Review runtime diagnostics and script errors. |

Scene editing and Game preview are separate panels. Play runs the runtime world; Stop restores the saved edit-scene snapshot. Save is available in edit mode. Undo/redo is disabled for scenes containing Physics bodies or unsupported serialized components.

## File System actions

The File System panel provides **New > File**, **New > Folder**, and **New > New Script**, plus **Edit > Cut/Copy/Paste/Rename/Delete**. The script includes optional 2D/3D Rigidbody movement and does not fail before a Physics body is attached. Cut, copy, and paste work for files and directories; pasting into an occupied name creates a numbered copy. Delete asks for confirmation and removes a folder's contents. Keyboard shortcuts are `Ctrl+Shift+N` (new file), `Ctrl+X`, `Ctrl+C`, `Ctrl+V`, `F2`, and `Delete`. Double-click folders to navigate; double-click a `.stratium` scene to load it. Other files are selected for inspection without opening an external editor.

The File System API rejects paths outside the project. Symbolic links are not listed, and directory copy rejects symbolic links rather than following them.

## PNG Sprite Sheets

Place a sidecar next to the PNG named `<image>.sprites.json`, for example `sprites/player.png.sprites.json`:

```json
{
  "format": "stratium.sprite_sheet",
  "version": 1,
  "columns": 6,
  "rows": 2,
  "frame_count": 10,
  "start_frame": 0,
  "frames_per_second": 12,
  "autoplay": true,
  "loop": true,
  "ping_pong": false
}
```

Creating a sprite from that PNG imports the sidecar. The Inspector exposes frame, FPS, Playing, Loop, and Ping-pong controls. Playback reuses the original GPU texture and selects frame UVs in the 2D shader. Metadata and playback state are saved by scene serializer version 7.

## Scenes and components

- 2D scenes use the orthographic Scene view and 2D renderables; 3D scenes use the perspective Scene view and 3D renderables.
- New scene templates create a primary camera. The Game panel uses that camera's Transform and projection settings instead of the editor orbit camera.
- Camera settings and Light component data are saved with the scene. Directional and Point Light values affect 3D rendering in the Game and Scene views.
- Asset IDs are project-relative, and GPU handles are recreated when a scene is opened.
- Scene files use JSON schema v1 and internal serializer version 7. Legacy versions 1–6 remain readable. Sprite Sheet metadata/playback state is persisted in version 7.

## Preferences

Choose **Stratium Dark** or **Stratium Light** under **View**, and adjust UI scale from **View > UI Scale**. Scale changes rebuild the base ImGui style before applying scale, avoiding cumulative rounding that could reduce style dimensions to zero. Inter is used for interface text, JetBrains Mono for console text, and Lucide glyphs for selected controls.

## Current limitations

The Editor is an early-development MVP, not a production-ready IDE. Asset import coverage is format-specific, and only the first enabled Light currently affects 3D rendering. Game export, Linux Engine/Editor support, and macOS support are not available. See the [roadmap](ROADMAP.md) and [build guide](BUILDING.md) for current platform status.
