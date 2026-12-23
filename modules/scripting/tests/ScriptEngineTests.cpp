#include "StratiumEngine/Scripting/ScriptEngine.hpp"
#include "StratiumEngine/Assets/AssetManager.hpp"
#include "StratiumEngine/Audio/AudioEngine.hpp"
#include "StratiumEngine/Core/World.hpp"
#include "StratiumEngine/Input/InputManager.hpp"
#include "StratiumEngine/Physics/Physics2DWorld.hpp"
#include "StratiumEngine/Physics/PhysicsWorld.hpp"
#include "StratiumEngine/Graphics/MeshRender2D.hpp"
#include "StratiumEngine/Graphics/SceneComponents.hpp"
#include "StratiumEngine/Graphics/SpriteSheet.hpp"
#include "../src/LuaHeapAllocator.hpp"

#include <cstdlib>
#include <chrono>
#include <cmath>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>
#include <thread>

namespace {

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void WriteLittleEndian16(std::ofstream& file, std::uint16_t value)
    {
        file.put(static_cast<char>(value & 0xFF));
        file.put(static_cast<char>((value >> 8) & 0xFF));
    }

    void WriteLittleEndian32(std::ofstream& file, std::uint32_t value)
    {
        for (const int shift : {0, 8, 16, 24}) {
            file.put(static_cast<char>((value >> shift) & 0xFF));
        }
    }

    void WriteSilentWave(const std::filesystem::path& path)
    {
        constexpr std::uint32_t SampleBytes = 32;
        std::ofstream file{path, std::ios::binary};
        file.write("RIFF", 4);
        WriteLittleEndian32(file, 36 + SampleBytes);
        file.write("WAVEfmt ", 8);
        WriteLittleEndian32(file, 16);
        WriteLittleEndian16(file, 1);
        WriteLittleEndian16(file, 1);
        WriteLittleEndian32(file, 8000);
        WriteLittleEndian32(file, 16000);
        WriteLittleEndian16(file, 2);
        WriteLittleEndian16(file, 16);
        file.write("data", 4);
        WriteLittleEndian32(file, SampleBytes);
        for (std::uint32_t i = 0; i < SampleBytes; ++i) {
            file.put('\0');
        }
        Check(static_cast<bool>(file),
            "Lua WAV asset fixture should be writable");
    }

    void TestWorldBindingsAndRestrictedLibraries()
    {
        Stratium::World world;
        Stratium::Scripting::ScriptEngine scripting;
        Check(scripting.Initialize(world), "script engine should initialize");
        Check(scripting.IsInitialized(), "script engine should report initialized state");

        const char* source = R"(
            assert(io == nil)
            assert(os == nil)
            assert(debug == nil)
            assert(package == nil)
            assert(dofile == nil)
            assert(loadfile == nil)
            assert(load == nil)
            assert(type(require) == "function")
            assert(not pcall(require, "ffi"))

            local Stratium = require("stratium")
            local audio = require("stratium.audio")
            local physics = require("stratium.physics")
            local assets = require("stratium.assets")
            local graphics = require("stratium.graphics")
            assert(type(audio.play) == "function")
            assert(type(physics.get_body_state) == "function")
            assert(type(assets.read_text) == "function")
            assert(type(graphics.is_available) == "function")
            local lua_math = require("stratium.math")
            assert(lua_math.dot(
                lua_math.vec3(1.0, 2.0, 3.0),
                lua_math.vec3(1.0, 2.0, 3.0)) == 14.0)
            assert(not pcall(lua_math.normalize, lua_math.vec3(0.0, 0.0, 0.0)))
            local input = require("stratium.input")
            assert(not input.is_available())
            local entity = Stratium.Entity.create("Console entity")
            assert(entity.index >= 0)
            local position = Stratium.Math.vec3(2.0, 3.0, 4.0)
            assert(Stratium.Transform.set_position(entity, position))
            position = Stratium.Transform.get_position(entity)
            assert(position.x == 2.0 and position.y == 3.0 and position.z == 4.0)
            assert(Stratium.Entity.destroy(entity))
            assert(Stratium.Transform.get_position(entity) == nil)
            assert(not pcall(require, "io"))
        )";
        Check(scripting.Execute(source, "world-bindings-test"),
            "Lua should manipulate World through the supported API");
        Check(world.EntityCount() == 0, "Lua entity destruction should update World");
        scripting.Shutdown();
        Check(!scripting.IsInitialized(), "script engine should shut down cleanly");
    }

    void TestGameplayFacingBindings()
    {
        const auto temporary_directory =
            std::filesystem::temp_directory_path() /
            ("StratiumLuaGameplay-" +
             std::to_string(std::chrono::steady_clock::now()
                                .time_since_epoch()
                                .count()));
        const auto scripts_directory =
            temporary_directory / "assets" / "scripts";
        std::filesystem::create_directories(scripts_directory);
        {
            std::ofstream file(scripts_directory / "gameplay.lua", std::ios::binary);
            file << R"(
                local Stratium = require("stratium")
                function on_start(self)
                    local parent = Stratium.Entity.create("Parent")
                    local mover = Stratium.Entity.create("Mover")
                    assert(Stratium.Transform.set_position(
                        parent, Stratium.Math.vec3(0, 0, 0)))
                    assert(Stratium.Transform.set_position(
                        mover, Stratium.Math.vec3(0, 0, 0)))
                    assert(Stratium.ECS.set_parent(mover, parent))
                    assert(Stratium.ECS.get_parent(mover) == parent)
                    assert(Stratium.Transform.translate(
                        mover, Stratium.Math.vec3(1, 2, 3)))
                    local position = Stratium.Transform.get_position(mover)
                    assert(position.x == 1 and position.y == 2 and position.z == 3)

                    local quarter_turn = Stratium.Math.quat(
                        0.70710678, 0, 0, 0.70710678)
                    assert(Stratium.Transform.rotate(mover, quarter_turn))
                    local rotation = Stratium.Transform.get_rotation(mover)
                    assert(math.abs(rotation.w - 0.70710678) < 0.0001)
                    assert(math.abs(rotation.z - 0.70710678) < 0.0001)
                    assert(Stratium.Math.dot(
                        Stratium.Math.vec3(1, 0, 0),
                        Stratium.Math.vec3(0, 1, 0)) == 0)
                    assert(Stratium.Math.length(
                        Stratium.Math.vec3(3, 4, 0)) == 5)
                    assert(not pcall(
                        Stratium.Math.normalize,
                        Stratium.Math.vec3(0, 0, 0)))

                    assert(Stratium.Graphics.is_visible(self) == true)
                    assert(Stratium.Graphics.set_visible(self, false))
                    assert(Stratium.Graphics.is_visible(self) == false)
                    assert(Stratium.Graphics.set_layer(self, 7))
                    assert(Stratium.Graphics.set_tint(
                        self, Stratium.Math.vec4(0.25, 0.5, 0.75, 1)))
                    assert(not Stratium.Graphics.set_tint(
                        self, Stratium.Math.vec4(2, 0, 0, 1)))
                    assert(not Stratium.Graphics.set_visible(mover, true))
                    assert(not Stratium.Graphics.is_available())
                    local created, message = Stratium.Graphics.create_quad(
                        self, Stratium.Math.vec4(1, 1, 1, 1), 0)
                    assert(not created and message == "Renderer is unavailable.")
                    local loaded, asset_error =
                        Stratium.Graphics.create_sprite(
                            self, "assets/sprites/player.png", 0)
                    assert(not loaded and asset_error == "AssetManager is unavailable.")
                    assert(Stratium.Graphics.sprite_set_frame(self, 2))
                    assert(Stratium.Graphics.sprite_state(self).frame == 2)
                    assert(Stratium.Graphics.sprite_play(self, true))
                    assert(Stratium.Graphics.sprite_pause(self))

                    local camera = Stratium.Entity.create("Lua Camera")
                    assert(Stratium.Scene.add_camera(camera, true))
                    assert(Stratium.Scene.set_camera(
                        camera, true, 360, 1.2, 0.1, 500))
                    local camera_settings = Stratium.Scene.get_camera(camera)
                    assert(camera_settings.primary)
                    assert(camera_settings.orthographic_height == 360)
                    local light = Stratium.Entity.create("Lua Light")
                    assert(Stratium.Scene.add_light(
                        light, "point",
                        Stratium.Math.vec3(0.5, 0.75, 1), 3))
                    assert(Stratium.Scene.set_light(
                        light, "directional",
                        Stratium.Math.vec3(1, 0.5, 0.25), 2, true))
                    local light_settings = Stratium.Scene.get_light(light)
                    assert(light_settings.type == "directional")
                    assert(light_settings.intensity == 2)
                end
            )";
            Check(static_cast<bool>(file),
                "gameplay Lua fixture should be writable");
        }

        Stratium::World world;
        const auto sprite = world.CreateEntity("Sprite");
        world.GetRegistry().Emplace<Stratium::Graphics::MeshRender2D>(sprite);
        world.GetRegistry().Emplace<Stratium::Graphics::SpriteSheet>(
            sprite,
            Stratium::Graphics::SpriteSheet{
                "assets/sprites/player.png.sprites.json",
                4, 1, 4, 0, 12.0f, 0.0f,
                false, true, false, false});
        world.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            sprite, Stratium::LuaScriptComponent{
                        "assets/scripts/gameplay.lua", true});

        Stratium::Scripting::ScriptEngine scripting;
        Check(scripting.Initialize(world),
            "script engine should initialize for gameplay API tests");
        Check(scripting.StartScripts(temporary_directory / "assets"),
            "gameplay script should start");
        const auto script_error = scripting.GetScriptError(sprite);
        if (!script_error.empty()) {
            std::cerr << "Gameplay script error: " << script_error << '\n';
        }
        Check(script_error.empty(),
            "gameplay script should complete its API assertions");
        Stratium::ECS::Entity mover{};
        for (const auto entity : world.GetRegistry().GetAliveEntities()) {
            if (world.GetEntityName(entity) == "Mover") {
                mover = entity;
                break;
            }
        }
        const auto* transform = world.TryGetTransform(mover);
        Check(transform && transform->GetLocalPosition().x == 1.0f &&
                  transform->GetLocalPosition().y == 2.0f &&
                  transform->GetLocalPosition().z == 3.0f,
            "Lua translation should update the entity transform");
        const auto* renderable =
            world.GetRegistry().TryGet<Stratium::Graphics::MeshRender2D>(sprite);
        Check(renderable && !renderable->visible && renderable->layer == 7 &&
                  renderable->tint.x == 0.25f &&
                  renderable->tint.y == 0.5f &&
                  renderable->tint.z == 0.75f &&
                  renderable->tint.w == 1.0f,
            "Lua graphics bindings should update the existing sprite component");
        const auto* sprite_sheet =
            world.GetRegistry().TryGet<Stratium::Graphics::SpriteSheet>(
                sprite);
        Check(
            sprite_sheet && sprite_sheet->current_frame == 2 &&
                !sprite_sheet->playing && sprite_sheet->loop,
            "Lua Sprite Sheet controls should update animation state");
        bool found_camera = false;
        bool found_light = false;
        for (const auto entity : world.GetRegistry().GetAliveEntities()) {
            if (world.GetEntityName(entity) == "Lua Camera") {
                const auto* camera =
                    world.GetRegistry().TryGet<
                        Stratium::Graphics::camera_component>(
                        entity);
                found_camera = camera && camera->primary &&
                    camera->orthographic_height == 360.0f;
            } else if (world.GetEntityName(entity) == "Lua Light") {
                const auto* light =
                    world.GetRegistry().TryGet<
                        Stratium::Graphics::light_component>(
                        entity);
                found_light = light &&
                    light->type ==
                        Stratium::Graphics::light_type::directional &&
                    light->intensity == 2.0f;
            }
        }
        Check(found_camera && found_light,
            "Lua Scene bindings should create and update Camera/Light components");
        scripting.Shutdown();
        std::error_code cleanup_error;
        std::filesystem::remove_all(temporary_directory, cleanup_error);
        Check(!cleanup_error,
            "temporary gameplay Lua fixture should be removed");
    }

    void TestEntityIsolatedLifecycleReloadAndInstructionBudget()
    {
        const auto temporary_directory =
            std::filesystem::temp_directory_path() /
            ("StratiumLuaLifecycle-" +
             std::to_string(std::chrono::steady_clock::now()
                                .time_since_epoch()
                                .count()));
        const auto scripts_directory = temporary_directory / "scripts";
        std::filesystem::create_directories(scripts_directory);
        const auto stateful_script = scripts_directory / "stateful.lua";
        const auto runaway_script = scripts_directory / "runaway.lua";
        const auto destroyer_script = scripts_directory / "destroyer.lua";
        {
            std::ofstream file(stateful_script, std::ios::binary);
            file << R"(
                local Stratium = require("stratium")
                counter = 0
                function on_start(self)
                    counter = counter + 1
                    Stratium.Transform.set_position(
                        self, Stratium.Math.vec3(counter, 0, 0))
                end
                function on_tick(self, dt)
                    counter = counter + 1
                    Stratium.Transform.set_position(
                        self, Stratium.Math.vec3(counter, 0, 0))
                end
                function on_update(self, dt)
                    counter = counter + 1
                    Stratium.Transform.set_position(
                        self, Stratium.Math.vec3(counter, 0, 0))
                end
                function on_save(self)
                    return { counter = counter }
                end
                function on_reload(self, state)
                    counter = state.counter + 10
                    Stratium.Transform.set_position(
                        self, Stratium.Math.vec3(counter, 0, 0))
                end
                function on_destroy(self)
                    local position = Stratium.Transform.get_position(self)
                    position.x = position.x + 100
                    Stratium.Transform.set_position(self, position)
                end
            )";
        }
        {
            std::ofstream file(runaway_script, std::ios::binary);
            file << "function on_start(self) while true do end end\n";
        }
        {
            std::ofstream file(destroyer_script, std::ios::binary);
            file << R"(
                local Stratium = require("stratium")
                function on_tick(self, dt)
                    assert(Stratium.Entity.destroy(self))
                end
                function on_destroy(self)
                    Stratium.Entity.create("Destroy callback ran")
                end
            )";
        }

        Stratium::World world;
        const auto first = world.CreateEntity("First script");
        const auto second = world.CreateEntity("Second script");
        const auto runaway = world.CreateEntity("Runaway script");
        const auto destroyer = world.CreateEntity("Destroyer script");
        world.AddTransform(first);
        world.AddTransform(second);
        world.AddTransform(runaway);
        world.AddTransform(destroyer);
        world.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            first, Stratium::LuaScriptComponent{"assets/scripts/stateful.lua", true});
        world.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            second, Stratium::LuaScriptComponent{"assets/scripts/stateful.lua", true});
        world.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            runaway, Stratium::LuaScriptComponent{"assets/scripts/runaway.lua", true});
        world.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            destroyer, Stratium::LuaScriptComponent{"assets/scripts/destroyer.lua", true});

        Stratium::Scripting::ScriptEngine scripting;
        Check(scripting.Initialize(world),
            "script engine should initialize for entity lifecycle tests");
        Check(scripting.StartScripts(temporary_directory),
            "valid and failing scripts should not prevent Play startup");
        Check(scripting.GetScriptError(runaway).find("instruction budget") !=
                  std::string_view::npos,
            "infinite Lua execution should stop at the instruction budget");
        Check(world.TryGetTransform(first)->GetLocalPosition().x == 1.0f &&
              world.TryGetTransform(second)->GetLocalPosition().x == 1.0f,
            "each entity should receive a private environment for script globals");

        scripting.FixedUpdate(1.0f / 60.0f);
        Check(!world.IsAlive(destroyer),
            "entity destruction from a callback should be applied safely afterward");
        bool destroy_callback_ran = false;
        for (const auto entity : world.GetRegistry().GetAliveEntities()) {
            destroy_callback_ran |=
                world.GetEntityName(entity) == "Destroy callback ran";
        }
        Check(destroy_callback_ran,
            "on_destroy should run before Lua-requested entity destruction");
        scripting.Update(1.0f / 60.0f);
        Check(world.TryGetTransform(first)->GetLocalPosition().x == 3.0f &&
              world.TryGetTransform(second)->GetLocalPosition().x == 3.0f,
            "fixed and frame callbacks should run once per entity instance");
        Check(scripting.ReloadScript(first),
            "manual hot reload should preserve state through on_save/on_reload");
        scripting.FixedUpdate(1.0f / 60.0f);
        Check(world.TryGetTransform(first)->GetLocalPosition().x == 14.0f &&
              world.TryGetTransform(second)->GetLocalPosition().x == 4.0f,
            "hot reload should migrate only the selected entity's script state");

        {
            std::ofstream file(stateful_script, std::ios::binary | std::ios::trunc);
            file << R"(
                local Stratium = require("stratium")
                counter = 0
                function on_start(self)
                    counter = counter + 1
                    Stratium.Transform.set_position(
                        self, Stratium.Math.vec3(counter, 0, 0))
                end
                function on_tick(self, dt)
                    counter = counter + 5
                    Stratium.Transform.set_position(
                        self, Stratium.Math.vec3(counter, 0, 0))
                end
                function on_update(self, dt)
                end
                function on_save(self)
                    return { counter = counter }
                end
                function on_reload(self, state)
                    counter = state.counter + 20
                end
                function on_destroy(self)
                    local position = Stratium.Transform.get_position(self)
                    position.x = position.x + 100
                    Stratium.Transform.set_position(self, position)
                end
            )";
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{300});
        Check(scripting.ReloadChangedScripts(),
            "file changes should trigger automatic hot reload");
        scripting.FixedUpdate(1.0f / 60.0f);
        Check(world.TryGetTransform(first)->GetLocalPosition().x == 39.0f &&
              world.TryGetTransform(second)->GetLocalPosition().x == 29.0f,
            "automatic reload should migrate each entity's independent state");

        scripting.StopScripts();
        Check(world.TryGetTransform(first)->GetLocalPosition().x == 139.0f &&
              world.TryGetTransform(second)->GetLocalPosition().x == 129.0f,
            "on_destroy should run for active instances when Play stops");
        scripting.Shutdown();
        std::error_code cleanup_error;
        std::filesystem::remove_all(temporary_directory, cleanup_error);
        Check(!cleanup_error, "temporary Lua lifecycle assets should be removed");
    }

    void TestScriptErrorsAndLifecycle()
    {
        Stratium::World world;
        Stratium::Scripting::ScriptEngine coroutine_scripting;
        Stratium::Scripting::ScriptConfig coroutine_config;
        coroutine_config.open_coroutine_library = true;
        Check(!coroutine_scripting.Initialize(world, coroutine_config),
            "coroutines should be rejected when their instruction budget cannot be enforced");

        Stratium::Scripting::ScriptEngine scripting;
        Check(!scripting.Execute("return true"), "execution before initialization should fail");
        Check(!scripting.GetLastError().empty(), "uninitialized execution should report an error");

        Check(scripting.Initialize(world), "script engine should initialize for error tests");
        Check(!scripting.Initialize(world), "double initialization should be rejected");
        Check(!scripting.GetLastError().empty(), "double initialization should report an error");

        Check(!scripting.Execute("this is not valid Lua", "syntax-error-test"),
            "syntax errors should be returned to the caller");
        Check(scripting.GetLastError().find("syntax-error-test") != std::string::npos,
            "script errors should include the chunk name");
        Check(scripting.Execute("local value = 2 + 3; assert(value == 5)"),
            "a valid script should execute after a previous script error");
        Check(scripting.GetLastError().empty(), "successful execution should clear prior errors");
        Check(scripting.Execute(
                  "assert(not pcall(require, 'os')); assert(not pcall(require, 'debug'))"),
            "unallowlisted host modules should be rejected");
    }

    void TestLuaHeapAllocatorAccountingAndLimit()
    {
        Stratium::Scripting::Detail::LuaHeapAllocator allocator{16};
        auto* allocation = static_cast<unsigned char*>(
            Stratium::Scripting::Detail::LuaHeapAllocator::Reallocate(
                &allocator, nullptr, 0, 8));
        Check(allocation != nullptr && allocator.UsedBytes() == 8,
            "Lua allocator should account for new allocations");
        allocation[0] = 0x5A;

        allocation = static_cast<unsigned char*>(
            Stratium::Scripting::Detail::LuaHeapAllocator::Reallocate(
                &allocator, allocation, 8, 12));
        Check(allocation != nullptr && allocator.UsedBytes() == 12,
            "Lua allocator should account for allocation growth");
        allocation = static_cast<unsigned char*>(
            Stratium::Scripting::Detail::LuaHeapAllocator::Reallocate(
                &allocator, allocation, 12, 4));
        Check(allocation != nullptr && allocator.UsedBytes() == 4,
            "Lua allocator should account for allocation shrinkage");
        allocation = static_cast<unsigned char*>(
            Stratium::Scripting::Detail::LuaHeapAllocator::Reallocate(
                &allocator, allocation, 4, 16));
        Check(allocation != nullptr && allocator.UsedBytes() == 16,
            "Lua allocator should permit allocation exactly at its limit");

        auto* failed_growth =
            Stratium::Scripting::Detail::LuaHeapAllocator::Reallocate(
                &allocator, allocation, 16, 17);
        Check(failed_growth == nullptr && allocator.UsedBytes() == 16 &&
                  allocator.WasQuotaExceeded() && allocation[0] == 0x5A,
            "quota failure should preserve the existing allocation and accounting");
        Check(allocator.PeakBytes() == 16,
            "Lua allocator should track peak usage without exceeding its limit");
        Check(
            Stratium::Scripting::Detail::LuaHeapAllocator::Reallocate(
                &allocator, allocation, 16, 0) == nullptr &&
                allocator.UsedBytes() == 0,
            "Lua allocator should account for frees");
    }

    void TestLuaQuotaFailuresAreContextualAndRecoverable()
    {
        const auto temporary_directory =
            std::filesystem::temp_directory_path() /
            ("StratiumLuaQuota-" +
             std::to_string(std::chrono::steady_clock::now()
                                .time_since_epoch()
                                .count()));
        const auto scripts_directory = temporary_directory / "scripts";
        std::filesystem::create_directories(scripts_directory);
        {
            std::ofstream file(scripts_directory / "load_quota.lua",
                               std::ios::binary);
            file << "local data = string.rep('x', 80 * 1024 * 1024)\n";
        }
        {
            std::ofstream file(scripts_directory / "callback_quota.lua",
                               std::ios::binary);
            file << R"(
                function on_tick(self, dt)
                    local chunks = {}
                    while true do
                        chunks[#chunks + 1] = string.rep("x", 1024 * 1024)
                    end
                end
            )";
        }
        {
            std::ofstream file(scripts_directory / "healthy.lua",
                               std::ios::binary);
            file << R"(
                local Stratium = require("stratium")
                function on_tick(self, dt)
                    Stratium.Transform.set_position(
                        self, Stratium.Math.vec3(1, 0, 0))
                end
            )";
        }
        {
            std::ofstream file(scripts_directory / "reload.lua",
                               std::ios::binary);
            file << R"(
                function on_save(self) return {} end
                function on_reload(self, state) end
            )";
        }

        Stratium::World world;
        const auto load_failure = world.CreateEntity("Load quota");
        const auto callback_failure = world.CreateEntity("Callback quota");
        const auto healthy = world.CreateEntity("Healthy script");
        const auto reload = world.CreateEntity("Reload diagnostic");
        world.AddTransform(healthy);
        world.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            load_failure,
            Stratium::LuaScriptComponent{"assets/scripts/load_quota.lua", true});
        world.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            callback_failure,
            Stratium::LuaScriptComponent{
                "assets/scripts/callback_quota.lua", true});
        world.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            healthy, Stratium::LuaScriptComponent{"assets/scripts/healthy.lua", true});
        world.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            reload, Stratium::LuaScriptComponent{"assets/scripts/reload.lua", true});

        Stratium::Scripting::ScriptEngine scripting;
        Check(scripting.Initialize(world),
            "script engine should initialize for quota recovery tests");
        Check(scripting.StartScripts(temporary_directory),
            "one script load quota failure should not prevent other scripts starting");
        const auto load_error = scripting.GetScriptError(load_failure);
        Check(load_error.find("assets/scripts/load_quota.lua") !=
                  std::string_view::npos &&
                  load_error.find("callback load") != std::string_view::npos &&
                  load_error.find("entity") != std::string_view::npos &&
                  load_error.find("quota") != std::string_view::npos,
            "load quota failures should include asset, entity, callback, and quota context");

        {
            std::ofstream file(scripts_directory / "reload.lua",
                               std::ios::binary | std::ios::trunc);
            file << "this is not valid Lua\n";
        }
        Check(!scripting.ReloadScript(reload),
            "hot reload should preserve the current instance on load failure");
        const auto reload_error = scripting.GetScriptError(reload);
        Check(reload_error.find("assets/scripts/reload.lua") !=
                  std::string_view::npos &&
                  reload_error.find("hot-reload/load") != std::string_view::npos &&
                  reload_error.find("entity") != std::string_view::npos,
            "hot-reload failures should include asset, entity, and reload context");
        {
            std::ofstream file(scripts_directory / "reload.lua",
                               std::ios::binary | std::ios::trunc);
            file << R"(
                function on_save(self) return {} end
                function on_reload(self, state) end
            )";
        }
        Check(scripting.ReloadScript(reload) &&
                  scripting.GetScriptError(reload).empty(),
            "a corrected hot-reload should clear its prior error");

        scripting.FixedUpdate(1.0f / 60.0f);
        const auto callback_error = scripting.GetScriptError(callback_failure);
        Check(callback_error.find("assets/scripts/callback_quota.lua") !=
                  std::string_view::npos &&
                  callback_error.find("on_tick") != std::string_view::npos &&
                  callback_error.find("entity") != std::string_view::npos &&
                  callback_error.find("quota") != std::string_view::npos,
            "callback quota failures should include asset, entity, callback, and quota context");
        Check(std::abs(
                  world.TryGetTransform(healthy)->GetLocalPosition().x - 1.0f) <
                  0.001f,
            "quota failure in one callback should not stop other script instances");
        Check(scripting.Execute("assert(2 + 3 == 5)", "quota-recovery-test"),
            "Lua execution should remain usable after quota exhaustion");
        scripting.StopScripts();
        scripting.Shutdown();
        Check(scripting.Initialize(world) &&
                  scripting.Execute("assert(true)", "after-shutdown-test"),
            "the scripting engine should recover cleanly after shutdown");
        scripting.Shutdown();

        std::error_code cleanup_error;
        std::filesystem::remove_all(temporary_directory, cleanup_error);
        Check(!cleanup_error,
            "temporary Lua quota fixtures should be removed");
    }

    void TestReloadCallbacksCanDestroyTheirEntity()
    {
        const auto temporary_directory =
            std::filesystem::temp_directory_path() /
            ("StratiumLuaReloadDestroy-" +
             std::to_string(std::chrono::steady_clock::now()
                                .time_since_epoch()
                                .count()));
        const auto scripts_directory = temporary_directory / "scripts";
        std::filesystem::create_directories(scripts_directory);
        {
            std::ofstream file(scripts_directory / "save_destroyer.lua",
                               std::ios::binary);
            file << R"(
                local Stratium = require("stratium")
                function on_save(self)
                    assert(Stratium.Entity.destroy(self))
                    return {}
                end
                function on_destroy(self)
                    Stratium.Entity.create("Destroyed during save")
                end
            )";
        }
        {
            std::ofstream file(scripts_directory / "reload_destroyer.lua",
                               std::ios::binary);
            file << R"(
                local Stratium = require("stratium")
                function on_save(self)
                    return {}
                end
                function on_reload(self, state)
                    assert(Stratium.Entity.destroy(self))
                end
                function on_destroy(self)
                    Stratium.Entity.create("Destroyed during reload")
                end
            )";
        }
        {
            std::ofstream file(scripts_directory / "start_destroyer.lua",
                               std::ios::binary);
            file << "function on_save(self) return {} end\n";
        }

        Stratium::World world;
        const auto save_destroyer = world.CreateEntity("Save destroyer");
        const auto reload_destroyer = world.CreateEntity("Reload destroyer");
        const auto start_destroyer = world.CreateEntity("Start destroyer");
        world.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            save_destroyer,
            Stratium::LuaScriptComponent{"assets/scripts/save_destroyer.lua", true});
        world.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            reload_destroyer,
            Stratium::LuaScriptComponent{
                "assets/scripts/reload_destroyer.lua", true});
        world.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            start_destroyer,
            Stratium::LuaScriptComponent{"assets/scripts/start_destroyer.lua", true});

        Stratium::Scripting::ScriptEngine scripting;
        Check(scripting.Initialize(world),
            "script engine should initialize for reload destruction tests");
        Check(scripting.StartScripts(temporary_directory),
            "reload destruction scripts should start");
        Check(!scripting.ReloadScript(save_destroyer),
            "reload should stop if on_save destroys its entity");
        Check(!world.IsAlive(save_destroyer),
            "entity destruction from on_save should be applied after its callback");
        Check(!scripting.ReloadScript(reload_destroyer),
            "reload should stop if on_reload destroys its entity");
        Check(!world.IsAlive(reload_destroyer),
            "entity destruction from on_reload should be applied after its callback");

        {
            std::ofstream file(scripts_directory / "start_destroyer.lua",
                               std::ios::binary | std::ios::trunc);
            file << R"(
                local Stratium = require("stratium")
                function on_save(self)
                    return {}
                end
                function on_start(self)
                    assert(Stratium.Entity.destroy(self))
                end
            )";
        }
        Check(!scripting.ReloadScript(start_destroyer),
            "reload should stop if its replacement on_start destroys its entity");
        Check(!world.IsAlive(start_destroyer),
            "entity destruction from reload-time on_start should be applied safely");

        scripting.Shutdown();
        std::error_code cleanup_error;
        std::filesystem::remove_all(temporary_directory, cleanup_error);
        Check(!cleanup_error,
            "temporary reload destruction assets should be removed");
    }

    void TestRuntimeComponentChangesAndDeterministicOrder()
    {
        const auto temporary_directory =
            std::filesystem::temp_directory_path() /
            ("StratiumLuaRuntimeChanges-" +
             std::to_string(std::chrono::steady_clock::now()
                                .time_since_epoch()
                                .count()));
        const auto scripts_directory = temporary_directory / "scripts";
        std::filesystem::create_directories(scripts_directory);
        {
            std::ofstream file(scripts_directory / "first.lua", std::ios::binary);
            file << R"(
                local Stratium = require("stratium")
                function on_start(self)
                    Stratium.Transform.set_position(
                        self, Stratium.Math.vec3(1, 0, 0))
                end
                function on_tick(self, dt)
                    local position = Stratium.Transform.get_position(self)
                    position.x = position.x + 1
                    Stratium.Transform.set_position(self, position)
                end
                function on_update(self, dt)
                end
                function on_destroy(self)
                    local position = Stratium.Transform.get_position(self)
                    position.x = position.x + 100
                    Stratium.Transform.set_position(self, position)
                end
            )";
        }
        {
            std::ofstream file(scripts_directory / "second.lua", std::ios::binary);
            file << R"(
                local Stratium = require("stratium")
                function on_start(self)
                    Stratium.Transform.set_position(
                        self, Stratium.Math.vec3(5, 0, 0))
                end
                function on_update(self, dt)
                end
                function on_destroy(self)
                    local position = Stratium.Transform.get_position(self)
                    position.x = position.x + 100
                    Stratium.Transform.set_position(self, position)
                end
            )";
        }
        {
            std::ofstream file(
                scripts_directory / "ordered.lua", std::ios::binary);
            file << R"(
                local Stratium = require("stratium")
                function on_start(self)
                    Stratium.Entity.create("started-" .. self.index)
                end
                function on_tick(self, dt)
                    Stratium.Entity.create("ticked-" .. self.index)
                end
                function on_destroy(self)
                    Stratium.Entity.create("destroyed-" .. self.index)
                end
            )";
        }

        Stratium::World world;
        const auto changing = world.CreateEntity("Changing script");
        world.AddTransform(changing);
        Stratium::Scripting::ScriptEngine scripting;
        Check(scripting.Initialize(world),
            "script engine should initialize for runtime component changes");
        Check(scripting.StartScripts(temporary_directory),
            "script engine should start with no initial script components");

        world.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            changing, Stratium::LuaScriptComponent{"assets/scripts/first.lua", true});
        scripting.Update(1.0f / 60.0f);
        Check(world.TryGetTransform(changing)->GetLocalPosition().x == 1.0f,
            "a script component added during Play should run on_start");
        scripting.FixedUpdate(1.0f / 60.0f);
        Check(world.TryGetTransform(changing)->GetLocalPosition().x == 2.0f,
            "a runtime-added script should receive fixed updates");

        auto* changing_component =
            world.GetRegistry().TryGet<Stratium::LuaScriptComponent>(changing);
        Check(changing_component != nullptr,
            "runtime script component should remain attached");
        changing_component->enabled = false;
        scripting.Update(1.0f / 60.0f);
        Check(world.TryGetTransform(changing)->GetLocalPosition().x == 102.0f,
            "disabling a script component should invoke on_destroy");
        changing_component->enabled = true;
        scripting.Update(1.0f / 60.0f);
        Check(world.TryGetTransform(changing)->GetLocalPosition().x == 1.0f,
            "reenabling a script component should create a fresh instance");
        changing_component->asset_id = "assets/scripts/second.lua";
        scripting.Update(1.0f / 60.0f);
        Check(world.TryGetTransform(changing)->GetLocalPosition().x == 5.0f,
            "changing a script asset during Play should replace its instance");
        scripting.StopScripts();
        Check(world.TryGetTransform(changing)->GetLocalPosition().x == 105.0f,
            "the replacement instance should receive on_destroy when Play stops");
        scripting.Shutdown();

        Stratium::World ordered_world;
        const auto first = ordered_world.CreateEntity("First");
        const auto second = ordered_world.CreateEntity("Second");
        ordered_world.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            second,
            Stratium::LuaScriptComponent{"assets/scripts/ordered.lua", true});
        ordered_world.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            first,
            Stratium::LuaScriptComponent{"assets/scripts/ordered.lua", true});
        Stratium::Scripting::ScriptEngine ordered_scripting;
        Check(ordered_scripting.Initialize(ordered_world),
            "script engine should initialize for ordering checks");
        Check(ordered_scripting.StartScripts(temporary_directory),
            "ordered scripts should start");
        ordered_scripting.FixedUpdate(1.0f / 60.0f);

        std::vector<std::string> callback_created_names;
        for (const auto entity : ordered_world.GetRegistry().GetAliveEntities()) {
            const auto name = ordered_world.GetEntityName(entity);
            if (name.starts_with("started-") || name.starts_with("ticked-")) {
                callback_created_names.emplace_back(name);
            }
        }
        Check(callback_created_names ==
                  std::vector<std::string>{
                      "started-0", "started-1", "ticked-0", "ticked-1"},
            "script start and tick callbacks should use entity-index order");

        ordered_scripting.StopScripts();
        std::vector<std::string> destroy_names;
        for (const auto entity : ordered_world.GetRegistry().GetAliveEntities()) {
            const auto name = ordered_world.GetEntityName(entity);
            if (name.starts_with("destroyed-")) {
                destroy_names.emplace_back(name);
            }
        }
        Check(destroy_names ==
                  std::vector<std::string>{"destroyed-0", "destroyed-1"},
            "script destroy callbacks should use entity-index order");
        ordered_scripting.Shutdown();
        std::error_code cleanup_error;
        std::filesystem::remove_all(temporary_directory, cleanup_error);
        Check(!cleanup_error,
            "temporary Lua runtime change assets should be removed");
    }

    void TestSubsystemBindingsAndPhysicsEvents()
    {
        const auto temporary_directory =
            std::filesystem::temp_directory_path() /
            ("StratiumLuaSubsystems-" +
             std::to_string(std::chrono::steady_clock::now()
                                .time_since_epoch()
                                .count()));
        const auto asset_root = temporary_directory / "assets";
        const auto scripts_directory = asset_root / "scripts";
        std::filesystem::create_directories(scripts_directory);
        std::filesystem::create_directories(asset_root / "audio");
        std::filesystem::create_directories(asset_root / "data");
        {
            std::ofstream file(asset_root / "data" / "config.json",
                               std::ios::binary);
            file << R"({"difficulty":"normal"})";
        }
        WriteSilentWave(asset_root / "audio" / "tone.wav");
        {
            std::ofstream file(scripts_directory / "collision.lua",
                               std::ios::binary);
            file << R"(
                local Stratium = require("stratium")
                function on_start(self)
                end
                function on_tick(self, dt)
                end
                function on_update(self, dt)
                end
                function on_collision(self, event)
                    assert(event.other ~= nil)
                    assert(event.dimension == "2d")
                    local position = Stratium.Transform.get_position(self)
                    if event.type == "begin" then
                        position.x = position.x + 1
                    elseif event.type == "end" then
                        position.x = position.x + 10
                    else
                        error("unexpected collision event")
                    end
                    Stratium.Transform.set_position(self, position)
                end
            )";
        }
        {
            std::ofstream file(scripts_directory / "collision3d.lua",
                               std::ios::binary);
            file << R"(
                local Stratium = require("stratium")
                function on_start(self)
                end
                function on_tick(self, dt)
                end
                function on_update(self, dt)
                end
                function on_collision(self, event)
                    assert(event.other ~= nil and event.dimension == "3d")
                    local position = Stratium.Transform.get_position(self)
                    position.x = position.x + (event.type == "begin" and 1 or 10)
                    Stratium.Transform.set_position(self, position)
                end
            )";
        }

        Stratium::Assets::AssetManager assets;
        Check(assets.Initialize({asset_root}),
            "AssetManager should initialize for Lua asset tests");
        constexpr std::array<float, 17> ModelFixtureData{
            0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
        const std::string model_binary{
            reinterpret_cast<const char*>(ModelFixtureData.data()),
            sizeof(ModelFixtureData)};
        std::filesystem::create_directories(asset_root / "models");
        {
            std::ofstream file(
                asset_root / "models" / "runtime.bin", std::ios::binary);
            file.write(
                model_binary.data(),
                static_cast<std::streamsize>(model_binary.size()));
            Check(static_cast<bool>(file),
                "Lua glTF binary fixture should be written");
        }
        constexpr std::string_view ModelJson = R"({
            "asset":{"version":"2.0"},
            "buffers":[{"uri":"runtime.bin","byteLength":68}],
            "bufferViews":[
                {"buffer":0,"byteOffset":0,"byteLength":36},
                {"buffer":0,"byteOffset":36,"byteLength":8},
                {"buffer":0,"byteOffset":44,"byteLength":24}],
            "accessors":[
                {"bufferView":0,"componentType":5126,"count":3,"type":"VEC3",
                 "min":[0,0,0],"max":[1,1,0]},
                {"bufferView":1,"componentType":5126,"count":2,"type":"SCALAR",
                 "min":[0],"max":[1]},
                {"bufferView":2,"componentType":5126,"count":2,"type":"VEC3"}],
            "meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],
            "nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}],"scene":0,
            "animations":[{"name":"Move","samplers":[{"input":1,"output":2}],
                "channels":[{"sampler":0,"target":{"node":0,"path":"translation"}}]}]
        })";
        {
            std::ofstream file(
                asset_root / "models" / "runtime.gltf", std::ios::binary);
            file.write(ModelJson.data(),
                static_cast<std::streamsize>(ModelJson.size()));
            Check(static_cast<bool>(file),
                "Lua glTF model fixture should be written");
        }
        Stratium::Audio::AudioEngine audio;
        Stratium::Audio::AudioConfig audio_config;
        audio_config.sample_rate = 48000;
        audio_config.channels = 2;
        audio_config.no_device = true;
        Check(audio.Initialize(audio_config),
            ("audio should initialize without a physical device: " +
             audio.GetLastError()).c_str());
        Stratium::InputManager input;
        SDL_Event key_event{};
        key_event.type = SDL_EVENT_KEY_DOWN;
        key_event.key.scancode = SDL_SCANCODE_A;
        input.ProcessEvent(key_event);

        Stratium::Physics::PhysicsWorld physics;
        Stratium::Physics::PhysicsConfig physics_config;
        physics_config.gravity = {0.0f, 0.0f, 0.0f};
        physics_config.worker_threads = 1;
        Check(physics.Initialize(physics_config),
            "3D physics should initialize for Lua query tests");
        Stratium::Physics::Physics2DWorld physics_2d;
        Stratium::Physics::Physics2DConfig physics_2d_config;
        physics_2d_config.gravity = {0.0f, 0.0f};
        Check(physics_2d.Initialize(physics_2d_config),
            "2D physics should initialize for Lua query/event tests");

        Stratium::World world;
        Check(world.AttachPhysicsWorld(physics),
            "World should attach the 3D Physics module");
        Check(world.AttachPhysics2DWorld(physics_2d),
            "World should attach the 2D Physics module");
        const auto static_2d = world.CreateEntity("Static 2D");
        world.AddTransform(static_2d);
        Stratium::Physics::Body2DSettings static_2d_settings;
        static_2d_settings.motion = Stratium::Physics::Body2DMotion::Static;
        Check(world.AddRigidBody2D(static_2d, static_2d_settings) != nullptr,
            "World should create a static 2D body");
        const auto dynamic_2d = world.CreateEntity("Dynamic 2D");
        world.AddTransform(dynamic_2d).SetLocalPosition({0.25f, 0.0f, 0.0f});
        Stratium::Physics::Body2DSettings dynamic_2d_settings;
        dynamic_2d_settings.shape = Stratium::Physics::Shape2DType::Circle;
        dynamic_2d_settings.motion = Stratium::Physics::Body2DMotion::Dynamic;
        Check(world.AddRigidBody2D(dynamic_2d, dynamic_2d_settings) != nullptr,
            "World should create a dynamic 2D body");
        const auto static_3d = world.CreateEntity("Static 3D");
        world.AddTransform(static_3d).SetLocalPosition({5.0f, 0.0f, 0.0f});
        Stratium::Physics::BodySettings static_3d_settings;
        static_3d_settings.shape = Stratium::Physics::ShapeType::Sphere;
        static_3d_settings.motion = Stratium::Physics::BodyMotion::Static;
        Check(world.AddRigidBody(static_3d, static_3d_settings) != nullptr,
            "World should create a static 3D body");
        const auto dynamic_3d = world.CreateEntity("Dynamic 3D");
        world.AddTransform(dynamic_3d).SetLocalPosition({5.25f, 0.0f, 0.0f});
        auto dynamic_3d_settings = static_3d_settings;
        dynamic_3d_settings.motion = Stratium::Physics::BodyMotion::Dynamic;
        Check(world.AddRigidBody(dynamic_3d, dynamic_3d_settings) != nullptr,
            "World should create a dynamic 3D body");

        const Stratium::Scripting::ScriptServices services{
            &input, &assets, &audio, nullptr, &physics, &physics_2d};
        Stratium::Scripting::ScriptEngine scripting;
        Check(scripting.Initialize(world, services),
            "script engine should initialize with subsystem services");
        const char* query_source = R"(
            local Stratium = require("stratium")
            assert(not Stratium.Core.is_playing())
            assert(Stratium.Core.entity_count() == 4)
            assert(Stratium.ECS.get_name(Stratium.ECS.find_by_name("Static 2D")) ==
                "Static 2D")
            assert(Stratium.ECS.has_transform(Stratium.ECS.find_by_name("Static 2D")))
            assert(Stratium.Input.is_available())
            assert(Stratium.Input.was_key_pressed("A"))
            assert(Stratium.Input.is_key_down("A"))
            assert(not Stratium.Graphics.is_available())
            assert(not pcall(require, "stratium.editor"))

            local config, config_error =
                Stratium.Assets.read_text("assets/data/config.json")
            assert(config == '{"difficulty":"normal"}' and config_error == "")
            local forbidden, forbidden_error =
                Stratium.Assets.read_text("assets/audio/tone.wav")
            assert(forbidden == nil and forbidden_error ~= "")
            local escaped, escaped_error =
                Stratium.Assets.read_text("assets/../outside.json")
            assert(escaped == nil and escaped_error ~= "")
            local model, model_error =
                Stratium.Assets.load_model("assets/models/runtime.gltf")
            assert(model ~= nil, model_error)
            assert(model.handle > 0 and model.primitive_count == 1)
            assert(#model.animations == 1 and model.animations[1].name == "Move")
            local escaped_model, escaped_model_error =
                Stratium.Assets.load_model("assets/../outside.gltf")
            assert(escaped_model == nil and escaped_model_error ~= "")

            local sound_ok, sound_error =
                Stratium.Audio.play("assets/audio/tone.wav")
            assert(sound_ok, sound_error)
            assert(Stratium.Audio.is_playing("assets/audio/tone.wav"))
            local volume_ok, volume_error =
                Stratium.Audio.set_volume("assets/audio/tone.wav", 0.5)
            assert(volume_ok, volume_error)
            local master_ok, master_error = Stratium.Audio.set_master_volume(0.75)
            assert(master_ok, master_error)
            local stop_ok, stop_error =
                Stratium.Audio.stop("assets/audio/tone.wav")
            assert(stop_ok, stop_error)
            assert(not Stratium.Audio.is_playing("assets/audio/tone.wav"))

            local static_2d = Stratium.ECS.find_by_name("Static 2D")
            local static_state = Stratium.Physics.get_body_state(static_2d)
            assert(static_state.dimension == "2d")
            local dynamic_2d = Stratium.ECS.find_by_name("Dynamic 2D")
            assert(Stratium.Physics.set_linear_velocity_2d(
                dynamic_2d, Stratium.Math.vec2(1, 0)))
            assert(Stratium.Physics.apply_impulse_2d(
                dynamic_2d, Stratium.Math.vec2(0, 1)))
            assert(Stratium.Physics.set_linear_velocity_2d(
                dynamic_2d, Stratium.Math.vec2(0, 0)))
            local hit_2d, hit_2d_error = Stratium.Physics.raycast_2d(
                Stratium.Math.vec2(-3, 0), Stratium.Math.vec2(1, 0), 10)
            assert(hit_2d ~= nil, hit_2d_error)
            assert(hit_2d.entity == static_2d and hit_2d.distance > 2.4)

            local static_3d = Stratium.ECS.find_by_name("Static 3D")
            local static_3d_state =
                Stratium.Physics.get_body_state(static_3d)
            assert(static_3d_state.dimension == "3d")
            local dynamic_3d = Stratium.ECS.find_by_name("Dynamic 3D")
            assert(Stratium.Physics.set_linear_velocity_3d(
                dynamic_3d, Stratium.Math.vec3(1, 0, 0)))
            assert(Stratium.Physics.apply_impulse_3d(
                dynamic_3d, Stratium.Math.vec3(0, 1, 0)))
            assert(Stratium.Physics.set_linear_velocity_3d(
                dynamic_3d, Stratium.Math.vec3(0, 0, 0)))
            local hit_3d, hit_3d_error = Stratium.Physics.raycast_3d(
                Stratium.Math.vec3(3, 0, 0),
                Stratium.Math.vec3(1, 0, 0), 5)
            assert(hit_3d ~= nil, hit_3d_error)
            assert(hit_3d.entity == static_3d and hit_3d.distance > 1.4)
        )";
        Check(scripting.Execute(query_source, "subsystem-query-tests"),
            "Core/ECS/Input/Audio/Assets/Physics/Graphics Lua APIs should work");
        world.set_scene_type(Stratium::World::scene_type::three_dimensional);
        Check(scripting.Execute(R"(
            local Stratium = require("stratium")
            local root = Stratium.ECS.find_by_name("Dynamic 3D")
            local created, create_error = Stratium.Graphics.create_model(root, 1)
            assert(not created and create_error == "Renderer is unavailable.")
            local playing, play_error = Stratium.Graphics.play_animation(root, 1, true)
            assert(not playing and play_error == "Entity has no imported model.")
        )", "model-renderer-error-contract"),
            "Lua model creation should report a missing Renderer explicitly");
        world.set_scene_type(Stratium::World::scene_type::two_dimensional);

        world.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            static_2d,
            Stratium::LuaScriptComponent{
                "assets/scripts/collision.lua", true});
        world.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            dynamic_2d,
            Stratium::LuaScriptComponent{
                "assets/scripts/collision.lua", true});
        world.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            static_3d,
            Stratium::LuaScriptComponent{
                "assets/scripts/collision3d.lua", true});
        world.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            dynamic_3d,
            Stratium::LuaScriptComponent{
                "assets/scripts/collision3d.lua", true});
        Check(scripting.StartScripts(asset_root),
            "collision scripts should start");
        Check(scripting.Execute(
                  "assert(require('stratium').Core.is_playing())",
                  "play-state-test"),
            "Core Lua module should report Play state");

        const auto static_before = world.TryGetTransform(static_2d)->GetLocalPosition();
        const auto dynamic_before = world.TryGetTransform(dynamic_2d)->GetLocalPosition();
        const auto static_3d_before =
            world.TryGetTransform(static_3d)->GetLocalPosition();
        const auto dynamic_3d_before =
            world.TryGetTransform(dynamic_3d)->GetLocalPosition();
        Check(physics_2d.Step(1.0f / 60.0f) &&
                  physics.Step(1.0f / 60.0f),
            "overlapping 2D and 3D bodies should step");
        scripting.FixedUpdate(1.0f / 60.0f);
        const auto static_after_begin =
            world.TryGetTransform(static_2d)->GetLocalPosition();
        const auto dynamic_after_begin =
            world.TryGetTransform(dynamic_2d)->GetLocalPosition();
        const auto static_3d_after_begin =
            world.TryGetTransform(static_3d)->GetLocalPosition();
        const auto dynamic_3d_after_begin =
            world.TryGetTransform(dynamic_3d)->GetLocalPosition();
        const auto begin_error =
            std::string{ scripting.GetScriptError(static_2d) } + " / " +
            std::string{ scripting.GetScriptError(dynamic_2d) } + " / " +
            std::string{ scripting.GetScriptError(static_3d) } + " / " +
            std::string{ scripting.GetScriptError(dynamic_3d) };
        Check(std::abs(static_after_begin.x - static_before.x - 1.0f) < 0.01f &&
                  std::abs(dynamic_after_begin.x - dynamic_before.x - 1.0f) <
                      0.01f &&
                  std::abs(static_3d_after_begin.x - static_3d_before.x - 1.0f) <
                      0.01f &&
                  std::abs(dynamic_3d_after_begin.x - dynamic_3d_before.x - 1.0f) <
                      0.01f,
            ("collision begin should notify both script entities; deltas " +
             std::to_string(static_after_begin.x - static_before.x) + ", " +
             std::to_string(dynamic_after_begin.x - dynamic_before.x) +
             ", " + std::to_string(static_3d_after_begin.x - static_3d_before.x) +
             ", " + std::to_string(dynamic_3d_after_begin.x - dynamic_3d_before.x) +
             "; script errors: " + begin_error).c_str());

        const auto* dynamic_body =
            world.GetRegistry().TryGet<Stratium::RigidBody2D>(dynamic_2d);
        Check(dynamic_body != nullptr &&
                  physics_2d.SetTransform(
                      dynamic_body->GetHandle(), {10.0f, 0.0f}, 0.0f),
            "dynamic body should move before contact-end event");
        const auto* dynamic_body_3d =
            world.GetRegistry().TryGet<Stratium::RigidBody>(dynamic_3d);
        Check(dynamic_body_3d != nullptr &&
                  physics.SetPositionAndRotation(
                      dynamic_body_3d->GetHandle(), {10.0f, 0.0f, 0.0f},
                      {1.0f, 0.0f, 0.0f, 0.0f}),
            "dynamic 3D body should move before contact-end event");
        Check(physics_2d.Step(1.0f / 60.0f) &&
                  physics.Step(1.0f / 60.0f),
            "2D and 3D physics should emit contact-end events");
        const auto static_before_end =
            world.TryGetTransform(static_2d)->GetLocalPosition();
        const auto dynamic_before_end =
            world.TryGetTransform(dynamic_2d)->GetLocalPosition();
        const auto static_3d_before_end =
            world.TryGetTransform(static_3d)->GetLocalPosition();
        const auto dynamic_3d_before_end =
            world.TryGetTransform(dynamic_3d)->GetLocalPosition();
        scripting.FixedUpdate(1.0f / 60.0f);
        const auto static_after_end =
            world.TryGetTransform(static_2d)->GetLocalPosition();
        const auto dynamic_after_end =
            world.TryGetTransform(dynamic_2d)->GetLocalPosition();
        const auto static_3d_after_end =
            world.TryGetTransform(static_3d)->GetLocalPosition();
        const auto dynamic_3d_after_end =
            world.TryGetTransform(dynamic_3d)->GetLocalPosition();
        Check(std::abs(static_after_end.x - static_before_end.x - 10.0f) <
                      0.01f &&
                  std::abs(dynamic_after_end.x - dynamic_before_end.x - 10.0f) < 0.01f &&
                  std::abs(static_3d_after_end.x - static_3d_before_end.x - 10.0f) <
                      0.01f &&
                  std::abs(dynamic_3d_after_end.x - dynamic_3d_before_end.x - 10.0f) <
                      0.01f,
            "collision end should notify both script entities");

        scripting.StopScripts();
        Check(scripting.Execute(
                  "assert(not require('stratium').Core.is_playing())",
                  "stopped-state-test"),
            "Core Lua module should report stopped state");
        scripting.Shutdown();
        Check(world.DetachPhysicsWorld() && world.DetachPhysics2DWorld(),
            "World should detach physics services before cleanup");
        physics.Shutdown();
        physics_2d.Shutdown();
        audio.Shutdown();
        assets.Shutdown();
        std::error_code cleanup_error;
        std::filesystem::remove_all(temporary_directory, cleanup_error);
        Check(!cleanup_error,
            "temporary Lua subsystem assets should be removed");
    }

    void TestLuaSceneModeSelectionContract()
    {
        Stratium::World world;
        Stratium::Scripting::ScriptEngine scripting;
        Check(scripting.Initialize(world),
            "ScriptEngine should initialize for scene mode tests");
        Check(scripting.Execute(R"(
            local Stratium = require("stratium")
            assert(Stratium.Scene.is_2d())
            local changed, change_error = Stratium.Scene.set_mode("3d")
            assert(changed, change_error)
            assert(Stratium.Scene.is_3d())
            local invalid, invalid_error = Stratium.Scene.set_mode("4d")
            assert(not invalid and invalid_error ~= "")
            local entity = Stratium.Entity.create("Mode Locked Entity")
            local late, late_error = Stratium.Scene.set_mode("2d")
            assert(not late and late_error:find("before entities", 1, true))
        )", "lua-scene-mode-selection"),
            "Lua should select scene mode before creating entities only");
        Check(world.get_scene_type() ==
                  Stratium::World::scene_type::three_dimensional,
            "Lua scene mode selection should update World mode");
        scripting.Shutdown();
    }

    void TestLuaRuntime3DSampleCpuAssetAndCameraPath()
    {
        const std::filesystem::path sample_directory{
            STRATIUM_LUA_3D_SAMPLE_DIR};
        Stratium::Assets::AssetManager assets;
        Check(assets.Initialize({sample_directory / "assets"}),
            "Lua 3D sample AssetManager should initialize");

        Stratium::World world;
        Stratium::Scripting::ScriptServices services;
        services.assets = &assets;
        Stratium::Scripting::ScriptEngine scripting;
        Check(scripting.Initialize(world, services),
            "ScriptEngine should initialize for the Lua 3D sample");
        Check(scripting.LoadApplicationFile(sample_directory / "main.lua"),
            ("Lua 3D sample main.lua should load: " +
                scripting.GetLastError()).c_str());
        Check(scripting.StartApplication(),
            ("Lua 3D sample init should load its CPU model and camera: " +
                scripting.GetLastError()).c_str());
        Check(world.get_scene_type() ==
                  Stratium::World::scene_type::three_dimensional,
            "Lua 3D sample should select 3D scene mode");
        Check(scripting.Execute(
                  "assert(sample_model.primitive_count == 1) "
                  "assert(sample_model.source == 'assets/models/cube.gltf')",
                  "lua-3d-sample-asset-check"),
            ("Lua 3D sample should import its glTF model through Assets: " +
                scripting.GetLastError()).c_str());

        bool camera_configured = false;
        for (const auto entity : world.GetRegistry().GetAliveEntities()) {
            if (world.GetEntityName(entity) != "3D Sample Camera") {
                continue;
            }
            const auto* camera = world.GetRegistry().TryGet<
                Stratium::Graphics::camera_component>(entity);
            const auto* transform = world.TryGetTransform(entity);
            camera_configured = camera != nullptr && transform != nullptr &&
                camera->primary &&
                std::abs(camera->vertical_fov_radians - 0.7853981634f) <
                    0.0001f &&
                std::abs(transform->GetLocalPosition().z - 4.0f) < 0.0001f;
            break;
        }
        Check(camera_configured,
            "Lua 3D sample should configure a primary perspective camera");

        Check(scripting.StopApplication(),
            "Lua 3D sample should complete its shutdown callback");
        scripting.Shutdown();
        assets.Shutdown();
    }

    void TestLuaRuntime2DSampleCpuApplicationPath()
    {
        const std::filesystem::path sample_directory{
            STRATIUM_LUA_2D_SAMPLE_DIR};
        Stratium::World world;
        Stratium::Scripting::ScriptEngine scripting;
        Check(scripting.Initialize(world),
            "ScriptEngine should initialize for the Lua 2D sample");
        Check(scripting.LoadApplicationFile(sample_directory / "main.lua"),
            ("Lua 2D sample main.lua should load: " +
                scripting.GetLastError()).c_str());
        Check(scripting.StartApplication(),
            ("Lua 2D sample init should create its scene: " +
                scripting.GetLastError()).c_str());
        Check(world.get_scene_type() ==
                  Stratium::World::scene_type::two_dimensional,
            "Lua 2D sample should select 2D scene mode");

        bool sample_entity_created = false;
        for (const auto entity : world.GetRegistry().GetAliveEntities()) {
            if (world.GetEntityName(entity) == "Lua 2D Sample Quad") {
                sample_entity_created = true;
                break;
            }
        }
        Check(sample_entity_created,
            "Lua 2D sample should create its quad entity during init");
        Check(scripting.Execute(
                  "assert(type(update) == 'function') "
                  "assert(type(draw) == 'function')",
                  "lua-2d-sample-callback-check"),
            ("Lua 2D sample should define Runtime callbacks: " +
                scripting.GetLastError()).c_str());
        Check(scripting.StopApplication(),
            "Lua 2D sample should complete its shutdown callback");
        scripting.Shutdown();
    }

    void TestLuaApplicationLifecycleAndErrors()
    {
        const auto temporary_directory =
            std::filesystem::temp_directory_path() /
            ("StratiumLuaApplication-" + std::to_string(
                std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(temporary_directory);

        const auto main_script = temporary_directory / "main.lua";
        {
            std::ofstream file(main_script);
            Check(file.is_open(), "main.lua fixture should be created");
            file << R"lua(
local Stratium = require("stratium")
local Runtime = require("stratium.runtime")
events = {}
function init()
    table.insert(events, "init")
end
function update(dt)
    assert(math.abs(dt - 0.25) < 0.0001)
    table.insert(events, "update")
    local ok, err = Runtime.quit()
    assert(ok, err)
end
function draw()
    table.insert(events, "draw")
end
function quit()
    table.insert(events, "quit")
end
)lua";
        }

        Stratium::World world;
        Stratium::Scripting::ScriptEngine scripting;
        bool quit_requested = false;
        Stratium::Scripting::ScriptServices services;
        services.request_quit = [&quit_requested] {
            quit_requested = true;
        };
        Check(scripting.Initialize(world, services),
            "ScriptEngine should initialize for application lifecycle tests");
        Check(!scripting.StartApplication(),
            "application start should fail before loading a main script");
        Check(scripting.LoadApplicationFile(main_script),
            "valid main.lua should load");
        Check(scripting.StartApplication(),
            "application init callback should run");
        Check(scripting.UpdateApplication(0.25f),
            "application update callback should receive delta time");
        Check(quit_requested,
            "stratium.runtime.quit should notify the host service");
        Check(scripting.DrawApplication(),
            "application draw callback should run");
        Check(scripting.StopApplication(),
            "application quit callback should run");
        Check(scripting.Execute(
                  "assert(table.concat(events, ',') == "
                  "'init,update,draw,quit')",
                  "application-order-test"),
            "application callbacks should run in lifecycle order");

        const auto invalid_callback = temporary_directory / "invalid.lua";
        {
            std::ofstream file(invalid_callback);
            Check(file.is_open(), "invalid callback fixture should be created");
            file << "update = 12\n";
        }
        Check(!scripting.LoadApplicationFile(invalid_callback),
            "non-function application callbacks should be rejected");
        Check(scripting.GetLastError().find("must be a function") !=
                  std::string::npos,
            "invalid application callback should report its expected type");

        const auto failing_update = temporary_directory / "failure.lua";
        {
            std::ofstream file(failing_update);
            Check(file.is_open(), "failing callback fixture should be created");
            file << "function init() end\n"
                    "function update() error('update fixture failure') end\n";
        }
        Check(scripting.LoadApplicationFile(failing_update),
            "valid callback definitions should load after a rejected file");
        Check(scripting.StartApplication(),
            "failing update application should initialize");
        Check(!scripting.UpdateApplication(0.1f),
            "Lua application callback errors should be returned to the host");
        Check(scripting.GetLastError().find("update fixture failure") !=
                  std::string::npos,
            "application error should include the Lua failure detail");
        Check(scripting.GetLastError().find("update") != std::string::npos,
            "application error should include callback context");
        Check(scripting.StopApplication(),
            "application should still stop after an update failure");
        scripting.Shutdown();

        Stratium::Scripting::ScriptEngine no_runtime_service;
        Check(no_runtime_service.Initialize(world),
            "ScriptEngine should initialize without host services");
        Check(no_runtime_service.Execute(
                  "local ok, err = require('stratium.runtime').quit(); "
                  "assert(not ok and err == 'Runtime quit service is unavailable.')",
                  "missing-runtime-service-test"),
            "missing runtime services should return an explicit Lua error");
        no_runtime_service.Shutdown();

        std::error_code cleanup_error;
        std::filesystem::remove_all(temporary_directory, cleanup_error);
        Check(!cleanup_error,
            "temporary Lua application fixtures should be removed");
    }

} // namespace

int main()
{
    TestLuaHeapAllocatorAccountingAndLimit();
    TestWorldBindingsAndRestrictedLibraries();
    TestGameplayFacingBindings();
    TestScriptErrorsAndLifecycle();
    TestLuaQuotaFailuresAreContextualAndRecoverable();
    TestEntityIsolatedLifecycleReloadAndInstructionBudget();
    TestReloadCallbacksCanDestroyTheirEntity();
    TestRuntimeComponentChangesAndDeterministicOrder();
    TestSubsystemBindingsAndPhysicsEvents();
    TestLuaSceneModeSelectionContract();
    TestLuaRuntime2DSampleCpuApplicationPath();
    TestLuaRuntime3DSampleCpuAssetAndCameraPath();
    TestLuaApplicationLifecycleAndErrors();
    std::cout << "Scripting tests passed.\n";
    return EXIT_SUCCESS;
}
