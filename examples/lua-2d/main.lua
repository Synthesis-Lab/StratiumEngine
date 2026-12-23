local Stratium = require("stratium")
local player
local quad_created = false

function init()
    local ok, err = Stratium.Scene.set_mode("2d")
    assert(ok, err)

    player = Stratium.Entity.create("Lua 2D Sample Quad")
    assert(Stratium.Transform.set_position(
        player, Stratium.Math.vec3(0, 0, 0)))
end

function update(dt)
    if Stratium.Input.was_key_pressed("SPACE") then
        local ok, err = Stratium.Runtime.quit()
        assert(ok, err)
        return
    end

    local direction = 0
    if Stratium.Input.is_key_down("A") then direction = direction - 1 end
    if Stratium.Input.is_key_down("D") then direction = direction + 1 end
    if direction ~= 0 then
        Stratium.Transform.translate(
            player, Stratium.Math.vec3(direction * 200 * dt, 0, 0))
    end
end

function draw()
    if not quad_created then
        local ok, err = Stratium.Graphics.create_quad(
            player, Stratium.Math.vec4(0.25, 0.7, 1, 1), 0)
        assert(ok, err)
        quad_created = true
    end
end

function quit()
end