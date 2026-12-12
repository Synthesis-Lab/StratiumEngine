#include "StratiumEngine/Core/World.hpp"
#include "StratiumEngine/Scripting/ScriptEngine.hpp"

#include <cstdlib>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>

namespace {

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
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

} // namespace

int main()
{
    TestWorldBindingsAndRestrictedLibraries();
    TestScriptErrorsAndLifecycle();
    TestEntityIsolatedLifecycleReloadAndInstructionBudget();
    TestReloadCallbacksCanDestroyTheirEntity();
    std::cout << "Scripting tests passed.\n";
    return EXIT_SUCCESS;
}
