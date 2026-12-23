# Asset formats and import boundaries

**Language:** English · [Türkçe](tr/ASSET_FORMATS.md)

`Stratium::Assets::ModelAsset` contains CPU-side primitives, materials, texture references, nodes, and scenes. Importers do not create or own Renderer handles; Graphics is responsible for image decoding and GPU upload.

## Wavefront OBJ and MTL

- `v`, `vt`, and `vn` position, texture-coordinate, and normal records are accepted. `f` supports positive and negative one-based indices and triangulates polygons as a fan; malformed or out-of-range references fail with a line diagnostic.
- `o` and `g` names and `usemtl` boundaries are retained as separate mesh primitives. `mtllib` resolves relative to the OBJ file and material libraries are loaded through the project AssetManager root.
- Missing texture coordinates use zero UVs; missing normals are generated per face. `s` smoothing-group records are accepted but do not alter generated normals.
- MTL supports `newmtl`, `Ka`, `Kd`, `Ks`, `Ke`, `d`, `Tr`, `Tf`, `Ns`, `Ni`, `sharpness`, and `illum`. `map_Kd` supports a plain relative image path; common image extensions are PNG, JPEG, and KTX2. Texture paths resolve relative to the MTL file, must remain inside the AssetManager root, and must refer to an existing file.
- Other MTL directives, texture-map options, and map types fail explicitly rather than being silently discarded. Path escapes, duplicate materials, malformed values, oversized files/lines, and unsupported texture formats also fail explicitly.

## glTF 2.0 core CPU import

The shared Assets importer accepts `.gltf` and `.glb`, using root-confined external resources, base64 data URIs, and GLB binary chunks. It decodes dense and sparse accessors and preserves mesh attributes/indices/topology, node transforms and hierarchy, scenes, core metallic-roughness materials, PNG/JPEG image bytes and sampler settings, animation channels with `STEP`/`LINEAR`/`CUBICSPLINE`, skins/inverse-bind matrices, and morph position/normal/tangent deltas. The CPU vertex contract stores up to eight `TEXCOORD_n` sets and two `JOINTS_n`/`WEIGHTS_n` sets; higher sets fail explicitly. Optional glTF extensions, including `KHR_texture_transform`, fail with a named error rather than being ignored.

CPU CTest covers `.gltf` and `.glb`, dense and sparse accessors, external image/buffer resolution, malformed bounds, unsupported extensions, PBR/sampler fields, scene hierarchy, and animation-to-skin/morph sampling. `Stratium::Assets::ModelAsset` owns only CPU data; it does not create Renderer handles.

## Lua Runtime model API

`stratium.Scene.set_mode("3d")` selects a 3D Runtime scene before any entities are created. `stratium.Assets.load_model("assets/models/character.glb")` returns a model resource table and animation metadata, or `nil, error`. Paths are confined to the project AssetManager root. In an initialized 3D Runtime, `stratium.Graphics.create_model(root_entity, model.handle)` creates the selected scene beneath an existing root entity; call it from `init`, `update`, or `draw` (all run before the renderer opens the frame). Animation indices are one-based: `play_animation(entity, index, loop)`, `pause_animation(entity)`, `stop_animation(entity)`, and `animation_state(entity)` control the instance. Model resources are released when ScriptEngine shuts down; destroying the root removes its model entities and meshes.

The current Renderer consumes base-color textures and scalar base-color/metallic/roughness values; other imported PBR texture slots remain available in CPU data but are not yet sampled by its shader. Runtime upload currently accepts triangle, triangle-strip, and triangle-fan primitives (strips/fans are expanded); points and line topologies are rejected. The CPU importer preserves node matrices, but Runtime Transform cannot represent shear or perspective matrices, so model instantiation reports an explicit error for those transforms. The Editor remains frozen for Alpha and is not part of the Runtime dependency graph.

## Image decode verification

Graphics currently decodes PNG, JPEG, and KTX2 encoded bytes to RGBA8 CPU images. CTest includes a real generated PNG fixture with exact RGBA/alpha assertions, a JPEG fixture with dimension/opaque-alpha checks, and malformed PNG/JPEG rejection checks. This verifies the decoder path; it does not claim that every possible image encoding variation is supported.

Run the CPU coverage with the standard Windows preset:

```powershell
cmake --build --preset windows-debug
ctest --test-dir out\build\clang-cl\windows-debug --output-on-failure
```