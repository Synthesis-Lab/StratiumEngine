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