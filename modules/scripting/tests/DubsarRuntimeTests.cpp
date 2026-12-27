#include "StratiumEngine/Core/World.hpp"
#include "StratiumEngine/DSL/Compiler.hpp"
#include "StratiumEngine/Input/InputManager.hpp"
#include "StratiumEngine/Scripting/DubsarCAbi.h"
#include "StratiumEngine/Scripting/DubsarRuntime.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

namespace {

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    bool ApproxEqual(float a, float b, float epsilon = 1e-4f)
    {
        return std::fabs(a - b) <= epsilon;
    }

    void TestDubsarCapabilitiesJitAndInterpreter()
    {
        constexpr std::string_view source = R"dsl(
import stratium;
import stratium.entity;
import stratium.input;
import stratium.math;
import stratium.transform;

fn init() -> void {
    let v2 = math.vec2(3.0, 4.0);
    let len2 = math.length(v2);
    if len2 < 4.99 || len2 > 5.01 {
        stratium.runtime.quit();
    }

    let v3 = math.vec3(1.0, 2.0, 2.0);
    let len3 = math.length(v3);
    if len3 < 2.99 || len3 > 3.01 {
        stratium.runtime.quit();
    }

    let v4 = math.vec4(2.0, 0.0, 0.0, 0.0);
    let len4 = math.length(v4);
    if len4 < 1.99 || len4 > 2.01 {
        stratium.runtime.quit();
    }

    let q = math.quat(2.0, 0.0, 0.0, 0.0);
    if q.w < 0.99 || q.w > 1.01 {
        stratium.runtime.quit();
    }

    let down = input.is_key_down("SPACE");
    let pressed = input.was_key_pressed("SPACE");
    if down || pressed {
        stratium.runtime.quit();
    }

    let spawned = entity.create("Dubsar ABI Entity");
    if !entity.is_alive(spawned) {
        stratium.runtime.quit();
    }

    let set_ok = transform.set_position(spawned, v3);
    if !set_ok {
        stratium.runtime.quit();
    }
    let move_ok = transform.translate(spawned, math.vec3(4.0, -1.0, 3.0));
    if !move_ok {
        stratium.runtime.quit();
    }
    let pos = transform.get_position(spawned);
    if pos.x < 4.99 || pos.x > 5.01 || pos.y < 0.99 || pos.y > 1.01 ||
       pos.z < 4.99 || pos.z > 5.01 {
        stratium.runtime.quit();
    }
}

fn update(dt: f32) -> void {
    let a: i32 = 10;
    let b: i32 = 3;
    let q: i32 = a / b;
    let r: i32 = a % b;
    if q != 3 || r != 1 {
        stratium.runtime.quit();
    }
    if dt < 0.0 {
        stratium.runtime.quit();
    }
}

fn draw() -> void {}
fn quit() -> void {}
)dsl";

        const auto compilation =
            Stratium::DSL::CompileSource(source, "dubsar-abi-test.dbs");
        Check(compilation.Succeeded(),
            "Dubsar capability test source should compile cleanly");

        if (!Stratium::Scripting::DubsarRuntime::SupportsDubsarRuntime()) {
            Stratium::World world;
            Stratium::Scripting::DubsarRuntime runtime;
            Check(!runtime.Initialize(world),
                "PUC Lua must reject Dubsar runtime initialization");
            Check(runtime.GetLastError().find("LuaJIT 2.1") != std::string::npos,
                "PUC Lua rejection should mention LuaJIT 2.1 requirement");
            return;
        }

        for (const bool interpreter_only : {false, true}) {
            Stratium::World world;
            Stratium::InputManager input;
            bool quit_called = false;
            Stratium::Scripting::DubsarServices services;
            services.input = &input;
            services.request_quit = [&quit_called] { quit_called = true; };

            Stratium::Scripting::DubsarConfig config;
            config.disable_luajit_jit = interpreter_only;

            Stratium::Scripting::DubsarRuntime runtime;
            Check(runtime.Initialize(world, services, config),
                "DubsarRuntime should initialize in JIT and interpreter modes");
            Check(runtime.LoadSource(
                      compilation.generated->lua_source, "dubsar-abi-test.dbs"),
                "DubsarRuntime should load compiler-generated source");
            Check(runtime.Start(),
                "DubsarRuntime init lifecycle callback should succeed");
            Check(!quit_called,
                "Dubsar capability assertions should not trigger quit");

            const auto alive = world.GetRegistry().GetAliveEntities();
            Check(alive.size() == 1,
                "Dubsar entity.create should create one entity");
            const auto* transform = world.TryGetTransform(alive.front());
            Check(transform != nullptr,
                "Dubsar transform.set_position should add a Transform component");
            const auto pos = transform->GetLocalPosition();
            Check(ApproxEqual(pos.x, 5.0f) && ApproxEqual(pos.y, 1.0f) &&
                      ApproxEqual(pos.z, 5.0f),
                "Dubsar transform.set_position and translate should match");

            Check(runtime.Update(1.0f / 60.0f),
                "DubsarRuntime update lifecycle callback should succeed");
            Check(runtime.Draw(),
                "DubsarRuntime draw lifecycle callback should succeed");
            Check(runtime.Stop(),
                "DubsarRuntime quit lifecycle callback should succeed");
            runtime.Shutdown();
        }
    }

    void TestRuntimeQuitAndEntityDestroy()
    {
        if (!Stratium::Scripting::DubsarRuntime::SupportsDubsarRuntime()) {
            return;
        }

        constexpr std::string_view source = R"dsl(
import stratium.entity;
import stratium.runtime;

fn init() -> void {
    let e = entity.create("Temp");
    let ok = entity.destroy(e);
    if !ok || entity.is_alive(e) {
        return;
    }
    runtime.quit();
}
)dsl";

        const auto compilation =
            Stratium::DSL::CompileSource(source, "quit-destroy.dbs");
        Check(compilation.Succeeded(), "quit-destroy source should compile");

        Stratium::World world;
        bool quit_called = false;
        Stratium::Scripting::DubsarServices services;
        services.request_quit = [&quit_called] { quit_called = true; };

        Stratium::Scripting::DubsarRuntime runtime;
        Check(runtime.Initialize(world, services),
            "DubsarRuntime should initialize for quit/destroy test");
        Check(runtime.LoadSource(
                  compilation.generated->lua_source, "quit-destroy.dbs"),
            "DubsarRuntime should load quit/destroy chunk");
        Check(runtime.Start(), "DubsarRuntime Start should succeed");
        Check(quit_called, "runtime.quit should invoke host callback");
        Check(world.GetRegistry().GetAliveEntities().empty(),
            "entity.destroy should remove the created entity");
        runtime.Shutdown();
    }

    void TestSandboxBlocksRestrictedGlobalsAndBytecode()
    {
        if (!Stratium::Scripting::DubsarRuntime::SupportsDubsarRuntime()) {
            return;
        }

        Stratium::World world;
        Stratium::Scripting::DubsarRuntime runtime;
        Check(runtime.Initialize(world),
            "DubsarRuntime should initialize for sandbox test");

        // Reject binary bytecode chunk header (LuaJIT / Lua ESC signature).
        Check(!runtime.LoadSource(std::string_view{"\x1bLJ\x02", 4}, "bad.lj"),
            "DubsarRuntime must reject binary bytecode chunks");

        constexpr std::string_view probe = R"lua(
function init()
    local forbidden = {
        ffi, jit, io, os, debug, package,
        require, dofile, loadfile, load, loadstring,
        getfenv, setfenv, collectgarbage
    }
    for i = 1, 14 do
        if forbidden[i] ~= nil then
            __stratium_dsl_api.runtime.quit()
        end
    end
end
)lua";
        bool quit_called = false;
        runtime.Shutdown();
        Stratium::Scripting::DubsarServices services;
        services.request_quit = [&quit_called] { quit_called = true; };
        Check(runtime.Initialize(world, services),
            "DubsarRuntime should re-initialize after shutdown");
        Check(runtime.LoadSource(probe, "sandbox-probe.lua"),
            "Sandbox probe should load inside isolated environment");
        Check(runtime.Start(), "Sandbox probe init should execute");
        Check(!quit_called,
            "All restricted globals must be nil inside Dubsar sandbox");
        runtime.Shutdown();
    }

    void TestNumericErrorsAndInvalidKey()
    {
        if (!Stratium::Scripting::DubsarRuntime::SupportsDubsarRuntime()) {
            return;
        }

        constexpr std::string_view div_zero_source = R"dsl(
fn init() -> void {
    let a: i32 = 10;
    let b: i32 = 0;
    let c = a / b;
}
)dsl";
        const auto div_zero =
            Stratium::DSL::CompileSource(div_zero_source, "div-zero.dbs");
        Check(div_zero.Succeeded(), "div-zero source should compile");

        Stratium::World world;
        Stratium::Scripting::DubsarRuntime runtime;
        Check(runtime.Initialize(world),
            "DubsarRuntime should initialize for numeric error test");
        Check(runtime.LoadSource(
                  div_zero.generated->lua_source, "div-zero.dbs"),
            "div-zero chunk should load");
        Check(!runtime.Start(),
            "integer division by zero should return a runtime error");
        Check(runtime.GetLastError().find("division by zero") !=
                  std::string::npos,
            "numeric error should include division by zero detail");
        runtime.Shutdown();

        constexpr std::string_view bad_key_source = R"dsl(
import stratium.input;
fn init() -> void {
    let down = input.is_key_down("NOT_A_REAL_KEY");
}
)dsl";
        const auto bad_key =
            Stratium::DSL::CompileSource(bad_key_source, "bad-key.dbs");
        Check(bad_key.Succeeded(), "bad-key source should compile");
        Check(runtime.Initialize(world),
            "DubsarRuntime should initialize for bad key test");
        Check(runtime.LoadSource(bad_key.generated->lua_source, "bad-key.dbs"),
            "bad-key chunk should load");
        Check(!runtime.Start(),
            "unknown SDL scancode name should fail loudly");
        Check(runtime.GetLastError().find("scancode") != std::string::npos,
            "unknown key error should explain invalid scancode");
        runtime.Shutdown();
    }

} // namespace

int main()
{
    TestDubsarCapabilitiesJitAndInterpreter();
    TestRuntimeQuitAndEntityDestroy();
    TestSandboxBlocksRestrictedGlobalsAndBytecode();
    TestNumericErrorsAndInvalidKey();
    std::cout << "Dubsar runtime tests passed.\n";
    return EXIT_SUCCESS;
}
