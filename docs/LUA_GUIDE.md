# Stratium Engine Lua guide

Lua scripts run through `ScriptEngine` and are intended for trusted game logic. Lua is not a security sandbox. The Editor does not expose its internal API to scripts.

## Entity script lifecycle

Attach a `.lua` asset to an entity in the Inspector, then press Play. Each entity script gets its own environment and can define these callbacks:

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

For hot reload state migration, `on_save(self)` may return a Lua table and the reloaded script may implement `on_reload(self, state)`. If no `on_reload` exists, the reloaded instance uses `on_start`.

## Available modules

`require("stratium")` returns the root API table. The supported modules are:

- `stratium.core`: play state and entity count.
- `stratium.entity`: create/destroy entities and check their lifetime.
- `stratium.ecs`: entity names, lookup, Transform checks, and parent operations (`get_parent`, `set_parent`, `clear_parent`).
- `stratium.transform`: get/set local position, rotation, and scale; `translate` and `rotate` apply local changes.
- `stratium.math`: `vec2`, `vec3`, `vec4`, `quat`, dot/cross/length/distance/normalize, and vector `lerp`.
- `stratium.input`: keyboard, mouse, text, and modifier queries.
- `stratium.audio`: project WAV/OGG playback and volume controls. Operations that fail return `(false, error)`.
- `stratium.physics`: body-state and 2D/3D raycast queries, plus collision begin/end events. Lua cannot create or modify Physics bodies.
- `stratium.assets.read_text(asset_id)`: reads `.json`, `.toml`, `.txt`, or `.csv` under `assets/`, up to 1 MiB.
- `stratium.graphics`: create a 2D quad or sprite, and control visibility, 2D draw layer, and sprite tint on existing render components. Sprite assets must be PNG, JPEG, or supported KTX2 files under `assets/`. `create_quad` and `create_sprite` return `(success, error)`; sprite creation requires an initialized Renderer and AssetManager. The Editor API and low-level GPU handles are not exposed.
- `stratium.scene`: query 2D/3D mode; add, inspect, update, and remove Camera and Light components. Camera projection and Light type/color/intensity/enabled values feed the Game renderer. Invalid numeric values return `false`.
- `stratium.physics` also exposes `set_linear_velocity_2d/3d` and `apply_impulse_2d/3d` for the attached Rigidbody. Invalid entities, inactive services, and non-finite values return `false`.
- `stratium.graphics` Sprite Sheet controls are `sprite_play(entity, loop)`, `sprite_pause(entity)`, `sprite_set_frame(entity, frame)`, and `sprite_state(entity)`. They operate on the validated Sprite Sheet component attached by the Editor.

When a project is opened in the Editor, `.luarc.json`, VS Code extension recommendations, and `.stratium/lua/stratium.meta.lua` API declarations are created or refreshed. Double-clicking a `.lua` file, or selecting **Open in Visual Studio Code** from its context menu, opens the project workspace and the selected file in VS Code. Existing `.luarc.json` settings are retained and malformed configuration is reported in Editor Output.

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

Editor, arbitrary filesystem access, and unlisted modules are not available.

## Runtime limits and diagnostics

Script files are limited to 1 MiB. Loading and each callback have a 200,000-instruction budget. Each `ScriptEngine` VM has a shared 64 MiB Lua heap quota across entity scripts; native C++ allocations are outside this quota. `io`, `os`, `debug`, `package`, LuaJIT FFI, `dofile`, `loadfile`, and dynamic `load` are unavailable. These restrictions are resource limits, not a sandbox; run trusted scripts only.

Load, callback, and hot-reload failures include script asset, entity, and callback context in Editor Output and Inspector. Repeated copies of the same diagnostic are suppressed, and a failing script does not stop other entity scripts. The bound `World` must outlive its `ScriptEngine`.

See the [user guide](USER_GUIDE.md) for C++ scripting setup, and the [build guide](BUILDING.md) for selecting LuaJIT or Lua 5.4.
