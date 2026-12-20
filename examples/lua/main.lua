local Stratium = require("stratium")

local player

function init()
    player = Stratium.Entity.create("Lua Runtime Player")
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
end

function quit()
end