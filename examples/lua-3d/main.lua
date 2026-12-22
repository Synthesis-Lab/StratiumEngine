local Stratium = require("stratium")

local model_asset
local model_root
local model_instance_created = false

function init()
    local ok, err = Stratium.Scene.set_mode("3d")
    assert(ok, err)

    local camera = Stratium.Entity.create("3D Sample Camera")
    assert(Stratium.Transform.set_position(
        camera, Stratium.Math.vec3(0, 0, 4)))
    assert(Stratium.Scene.add_camera(camera, true))
    ok, err = Stratium.Scene.set_camera(
        camera, true, 720, 0.7853981634, 0.1, 100)
    assert(ok, err)

    local model_error
    model_asset, model_error = Stratium.Assets.load_model(
        "assets/models/cube.gltf")
    assert(model_asset, model_error)
    assert(model_asset.primitive_count == 1)
    sample_model = model_asset

    model_root = Stratium.Entity.create("glTF Cube")
end

function update()
    if Stratium.Input.was_key_pressed("SPACE") then
        local ok, err = Stratium.Runtime.quit()
        assert(ok, err)
    end
end

function draw()
    if not model_instance_created then
        local ok, err = Stratium.Graphics.create_model(
            model_root, model_asset.handle)
        assert(ok, err)
        model_instance_created = true
    end
end

function quit()
end