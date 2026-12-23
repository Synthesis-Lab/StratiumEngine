# Stratium Engine Lua Runtime/Framework guide

**Language:** English · [Türkçe](tr/LUA_GUIDE.md)

The Alpha usage path is the Lua-first Runtime/Framework: `StratiumEngine.Runtime` runs a project's `main.lua` and exposes the allowlisted `stratium.*` API. Lua is intended for trusted game logic; it is not a security sandbox. Entity-attached scripts are a separate workflow and are not required by Runtime projects.

The Framework targets separate 2D and 3D Runtime use cases, without promising equal feature parity. The [`../examples/lua-2d` sample](../examples/lua-2d) demonstrates 2D input, entity transforms, and quad rendering. The separate [`examples/lua-3d` sample](../examples/lua-3d) selects 3D scene mode, configures a perspective camera, loads its embedded glTF cube through `stratium.assets`, and creates the model instance through `stratium.graphics`; its CPU import/camera path is tested separately from Vulkan rendering. See [asset formats](ASSET_FORMATS.md) for current Runtime limits and the [roadmap](ROADMAP.md) for separate maturity gates.

## Run a Framework project

A project is a directory containing `main.lua` and, optionally, an `assets/` directory. CLion/CMake provides `StratiumEngine.Runtime.App` for [`../examples/lua-2d`](../examples/lua-2d) and `StratiumEngine.Runtime.App.Lua3D` for [`../examples/lua-3d`](../examples/lua-3d). Each target uses its sample source directory as the default project root and reads `main.lua` there at launch, so script edits do not require a Runtime rebuild. The Runtime confines asset access to the project's `assets/` child. See [Building and testing](BUILDING.md) for Windows setup and launch commands.

## Experimental DSL projects

The separate `.dsl` path is experimental and uses the Clang toolchain family: Clang-cl on Windows, Apple Clang on macOS/iOS, Clang on Linux, and Android NDK Clang on Android. The current DSL compiler inherits the Engine CMake compiler, while the LuaJIT integration still has a MinGW-specific build path; therefore the adopted Clang-based DSL/LuaJIT workflow is not yet implemented or supported. The former MinGW preset and CI job have been removed. The standard Clang-cl/Lua 5.4 Framework Runtime rejects DSL projects rather than falling back to PUC Lua. See [Building and testing](BUILDING.md) for the current toolchain status.

The Runtime compiles `.dsl` source before Engine startup and runs generated Lua 5.1 through LuaJIT JIT or its interpreter. The standalone `stratium-dsl check` and `stratium-dsl compile` commands are also available; compilation emits a `.dslmap` source map. Current capabilities are limited to lifecycle, math, basic entity operations, keyboard queries, and Transform—there is no ECS collection/query API yet, so the planned 10,000-entity performance baseline is deferred. See the [DSL design](DSL_DESIGN.md) and [build guide](BUILDING.md) for implementation status.

## Lua-first application lifecycle

Build `StratiumEngine.Runtime.App` and run `StratiumEngine.Runtime.exe <project-root>` to start a project without writing a game-specific C++ host. The runtime loads `<project-root>/main.lua`, confines its AssetManager root to `<project-root>/assets`, pumps SDL events before input/update callbacks, and renders the World after the application draw callback. This flow is inspired by LÖVE2D but does not provide LÖVE API compatibility.

The main Lua file runs in the application VM and may define these optional global callbacks:

```lua
local Stratium = require("stratium")

function init()
    local player = Stratium.Entity.create("Player")
    local ok, err = Stratium.Graphics.create_quad(
        player, Stratium.Math.vec4(0.25, 0.7, 1, 1), 0)
    assert(ok, err)
end

function update(dt)
    if Stratium.Input.was_key_pressed("SPACE") then
        local ok, err = Stratium.Runtime.quit()
        assert(ok, err)
    end
end

function draw()
    -- World render components are drawn after this callback.
end

function quit()
    -- Release application-owned Lua state.
end
```

`init` runs once after services are initialized; each frame polls events, runs fixed/entity updates, calls `update(dt)`, calls `draw()`, and renders the World. `stratium.runtime.quit()` requests loop termination; the host invokes `quit()` once during shutdown, including a window-close request. Callback failures stop the host and are reported to stderr with the callback name. Input queries are available through `stratium.input`, and the `stratium.runtime` module is also available directly with `require("stratium.runtime")`.

## Editor-managed entity scripts (separate workflow)

This workflow is separate from a project's `main.lua`; it is documented for the existing frozen Editor integration and is not needed to use the Alpha Runtime/Framework. Attach a `.lua` asset to an entity in the Inspector, then press Play. Each entity script gets its own environment and can define these callbacks:

```lua
local Stratium = require("stratium")

function on_start(self)
    -- Initialize instance state.
end

function on_tick(self, dt)
    -- Fixed-step simulation work.
end

function on_update(self, dt)
    -- Per-frame work.
end

function on_destroy(self)
    -- Release script-owned state.
end
```

`on_tick` runs on fixed simulation steps; `on_update` runs per frame. The first callback argument, `self`, is the entity handle (`Entity` userdata), not a Lua state table. Keep per-script Lua state in environment-level locals. When a component is disabled, replaced, or destroyed during Play, the current instance is stopped before a replacement starts. Stopping Play restores the edit-scene snapshot.

For hot-reload state migration, `on_save(self)` may return a Lua table and the reloaded script may implement `on_reload(self, state)`. If `on_reload` is absent, the replacement uses `on_start`.

## Available modules

`require("stratium")` returns the root API table. Supported modules are:

- `stratium.core`: play state and entity count.
- `stratium.entity`: create/destroy entities and check their lifetime.
- `stratium.ecs`: entity names, lookup, Transform checks, and parent operations (`get_parent`, `set_parent`, `clear_parent`).
- `stratium.transform`: get/set local position, rotation, and scale; `translate` and `rotate` apply local changes.
- `stratium.math`: `vec2`, `vec3`, `vec4`, `quat`, dot/cross/length/distance/normalize, and vector `lerp`.
- `stratium.input`: keyboard, mouse, text, and modifier queries.
- `stratium.audio`: project WAV/OGG playback and volume controls. Failed operations return `(false, error)`.
- `stratium.physics`: body-state and 2D/3D raycast queries, plus collision begin/end events. Lua cannot create or modify Physics bodies.
- `stratium.assets.read_text(asset_id)`: reads `.json`, `.toml`, `.txt`, or `.csv` under `assets/`, up to 1 MiB. `stratium.assets.load_model(asset_id)` imports `.gltf`/`.glb` into a CPU model resource and returns `{handle, source, primitive_count, texture_count, animations}` or `(nil, error)`; paths remain confined to the AssetManager root.
- `stratium.graphics`: create a 2D quad or sprite, and control visibility, 2D draw layer, and sprite tint on existing render components. `create_model(root_entity, model.handle)` creates the selected glTF scene under an existing root in an initialized 3D Runtime; it can be called from `init`, `update`, or `draw` before the renderer opens the frame. `play_animation(entity, index, loop)` uses one-based animation indices; `pause_animation`, `stop_animation`, and `animation_state` control/query playback. `create_model` returns `(success, error)`. Sprite assets must be PNG, JPEG, or supported KTX2 files under `assets/`; sprite creation requires an initialized Renderer and AssetManager. Model textures are uploaded on instance creation and released when ScriptEngine shuts down. The Editor API and low-level GPU handles are not exposed. See [asset formats](ASSET_FORMATS.md) for importer and Renderer limits.
- `stratium.scene`: `set_mode("2d"|"3d")` selects the project scene mode before any entities are created; query the result with `is_2d()`/`is_3d()`. Add, inspect, update, and remove Camera and Light components. Camera projection and Light type/color/intensity/enabled values feed the Game renderer. Invalid modes or late mode changes return `(false, error)`.
- `stratium.physics` also exposes `set_linear_velocity_2d/3d` and `apply_impulse_2d/3d` for the attached Rigidbody. Invalid entities, inactive services, and non-finite values return `false`.
- `stratium.graphics` Sprite Sheet controls are `sprite_play(entity, loop)`, `sprite_pause(entity)`, `sprite_set_frame(entity, frame)`, and `sprite_state(entity)`. They operate on a validated Sprite Sheet component, typically created in the existing Editor workflow.
- `stratium.runtime.quit()`: request that the Lua-first application loop exit; returns `(success, error)` when the host service is unavailable.

Opening a project in the Editor creates or refreshes `.luarc.json`, VS Code extension recommendations, and `.stratium/lua/stratium.meta.lua` API declarations. Double-clicking a `.lua` file or using **Open in Visual Studio Code** in its context menu opens the project workspace and selected file in VS Code. Existing `.luarc.json` settings are retained; malformed configuration is reported in Editor Output.

Example: spawn an untextured quad when Space is pressed and move the entity with the keyboard:

```lua
local Stratium = require("stratium")
local projectiles = {}

function on_update(self, dt)
    if Stratium.Input.was_key_pressed("SPACE") then
        local projectile = Stratium.Entity.create("Projectile")
        Stratium.Transform.set_position(
            projectile, Stratium.Transform.get_position(self))
        local ok, err = Stratium.Graphics.create_quad(
            projectile, Stratium.Math.vec4(1, 0.3, 0.1, 1), 1)
        assert(ok, err)
        projectiles[#projectiles + 1] = projectile
    end

    local direction = 0
    if Stratium.Input.is_key_down("A") then direction = direction - 1 end
    if Stratium.Input.is_key_down("D") then direction = direction + 1 end
    if direction ~= 0 then
        Stratium.Transform.translate(
            self, Stratium.Math.vec3(direction * 200 * dt, 0, 0))
    end
end
```

Editor internals, arbitrary filesystem access, and unlisted modules are unavailable.

## Runtime limits and diagnostics

Script files are limited to 1 MiB. Loading and each callback have a 200,000-instruction budget. Each `ScriptEngine` VM has a shared 64 MiB Lua heap quota across entity scripts; native C++ allocations are outside this quota. `io`, `os`, `debug`, `package`, LuaJIT FFI, `dofile`, `loadfile`, and dynamic `load` are unavailable. These are resource limits, not a sandbox; run trusted scripts only.

A future DSL is a separate, unimplemented direction. Its goal is a statically typed, high-performance, ECS-centered language whose scripts receive only explicitly exposed engine capabilities, with no ambient OS or arbitrary filesystem access. Any filesystem capability must be deliberately granted and project-root bounded. The threat model trusts project game code and does not promise OS-level isolation or security against untrusted mods; these goals do not change current Lua behavior.

For the Lua-first application, startup and callback failures stop the host and are reported to stderr with the callback context. Editor-managed entity-script load, callback, and hot-reload failures include script asset, entity, and callback context in Editor Output and Inspector; a failing entity script does not stop other entity scripts. The bound `World` must outlive its `ScriptEngine`.

See the [C++ API guide](USER_GUIDE.md) only when embedding `ScriptEngine` directly, and the [build guide](BUILDING.md) for selecting LuaJIT or Lua 5.4.
