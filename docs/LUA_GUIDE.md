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

`on_tick` runs on fixed simulation steps; `on_update` runs per frame. `self` is the script's entity-local state table. When a component is disabled, replaced, or destroyed during Play, the current instance is stopped before a replacement starts. Stopping Play restores the edit-scene snapshot.

For hot reload state migration, `on_save(self)` may return a Lua table and the reloaded script may implement `on_reload(self, state)`. If no `on_reload` exists, the reloaded instance uses `on_start`.

## Available modules

`require("stratium")` returns the root API table. The supported modules are:

- `stratium.core`: play state and entity count.
- `stratium.ecs`, `stratium.entity`, `stratium.transform`, `stratium.math`: entity lookup/names/parents and Transform/vector operations.
- `stratium.input`: keyboard, mouse, text, and modifier queries.
- `stratium.audio`: project WAV/OGG playback and volume controls. Operations that fail return `(false, error)`.
- `stratium.physics`: body-state and 2D/3D raycast queries, plus collision begin/end events. Lua cannot create or modify Physics bodies.
- `stratium.assets.read_text(asset_id)`: reads `.json`, `.toml`, `.txt`, or `.csv` under `assets/`, up to 1 MiB.
- `stratium.graphics.is_available()`: reports availability only; it does not expose render resources.

Editor, arbitrary filesystem access, and unlisted modules are not available.

## Runtime limits and diagnostics

Script files are limited to 1 MiB. Loading and each callback have a 200,000-instruction budget. Each `ScriptEngine` VM has a shared 64 MiB Lua heap quota across entity scripts; native C++ allocations are outside this quota. `io`, `os`, `debug`, `package`, LuaJIT FFI, `dofile`, `loadfile`, and dynamic `load` are unavailable. These restrictions are resource limits, not a sandbox; run trusted scripts only.

Load, callback, and hot-reload failures include script asset, entity, and callback context in Editor Output and Inspector. Repeated copies of the same diagnostic are suppressed, and a failing script does not stop other entity scripts. The bound `World` must outlive its `ScriptEngine`.

See the [user guide](USER_GUIDE.md) for C++ scripting setup, and the [build guide](BUILDING.md) for selecting LuaJIT or Lua 5.4.
