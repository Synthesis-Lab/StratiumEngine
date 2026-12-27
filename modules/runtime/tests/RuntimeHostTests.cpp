#include "StratiumEngine/Runtime/RuntimeHost.hpp"
#include "StratiumEngine/DSL/Compiler.hpp"
#include "StratiumEngine/Scripting/ScriptEngine.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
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

    std::filesystem::path MakeTemporaryProjectPath()
    {
        return std::filesystem::temp_directory_path() /
            ("StratiumRuntimeProject-" + std::to_string(
                std::chrono::steady_clock::now().time_since_epoch().count()));
    }

    void TestHostRejectsInvalidLifecycleCalls()
    {
        Stratium::Runtime::Host host;
        Check(!host.Run(), "Runtime host should reject Run before Initialize");
        Check(host.GetLastError().find("initialized") != std::string::npos,
            "Run before Initialize should provide an explicit error");
        Check(host.Shutdown(), "Shutdown before Initialize should be harmless");
    }

    void TestHostValidatesProjectAndMainScriptBeforeStartingServices()
    {
        const auto project_root = MakeTemporaryProjectPath();
        std::filesystem::create_directories(project_root);

        Stratium::Runtime::Host missing_script_host;
        Stratium::Runtime::HostConfig missing_script_config;
        missing_script_config.project_root = project_root;
        Check(!missing_script_host.Initialize(missing_script_config),
            "Runtime host should reject a missing main.lua");
        Check(missing_script_host.GetLastError().find("main script") !=
                  std::string::npos,
            "missing main.lua should be reported explicitly");
        Check(!missing_script_host.GetEngine().IsInitialized(),
            "missing main.lua should fail before Engine startup");
        Check(!std::filesystem::exists(project_root / "assets"),
            "invalid project entry should not create an asset directory");

        {
            std::ofstream dsl_script(project_root / "main.dbs");
            dsl_script << "fn init() -> void {}\n";
            Check(static_cast<bool>(dsl_script),
                "temporary Dubsar source should be written");
        }
        {
            std::ofstream lua_script(project_root / "main.lua");
            lua_script << "function init() end\n";
            Check(static_cast<bool>(lua_script),
                "temporary Lua source should be written");
        }
        Stratium::Runtime::HostConfig dsl_config;
        dsl_config.project_root = project_root;
        dsl_config.main_script = "main.dbs";
        if (!Stratium::Scripting::ScriptEngine::SupportsDslRuntime()) {
            Stratium::Runtime::Host dsl_host;
            Check(!dsl_host.Initialize(dsl_config),
                "PUC Lua Runtime should reject a Dubsar project before startup");
            Check(dsl_host.GetLastError().find("LuaJIT 2.1") !=
                      std::string::npos,
                "unsupported Dubsar backend should explain the LuaJIT requirement");
            Check(!dsl_host.GetEngine().IsInitialized() &&
                      !std::filesystem::exists(project_root / "assets"),
                "unsupported Dubsar project should fail before Engine startup");
        }

        if (Stratium::Scripting::ScriptEngine::SupportsDslRuntime()) {
            const auto invalid_dsl_path = project_root / "invalid.dbs";
            {
                std::ofstream invalid_dsl(invalid_dsl_path);
                invalid_dsl << "fn init() -> void {\n"
                               "    let invalid: i32 = true;\n"
                               "}\n";
                Check(static_cast<bool>(invalid_dsl),
                    "invalid Dubsar source should be written");
            }
            Stratium::Runtime::HostConfig invalid_dsl_config;
            invalid_dsl_config.project_root = project_root;
            invalid_dsl_config.main_script = "invalid.dbs";
            Stratium::Runtime::Host invalid_dsl_host;
            Check(!invalid_dsl_host.Initialize(invalid_dsl_config),
                "Runtime should reject Dubsar source with a type error");
            Check(invalid_dsl_host.GetLastError().find("invalid.dbs:2:") !=
                      std::string::npos,
                "Dubsar compilation errors should retain source line and column");
            Check(!invalid_dsl_host.GetEngine().IsInitialized() &&
                      !std::filesystem::exists(project_root / "assets"),
                "invalid Dubsar source should fail before Engine or asset startup");
        }

        Stratium::Runtime::HostConfig mismatched_dsl_config;
        mismatched_dsl_config.project_root = project_root;
        mismatched_dsl_config.scripting.dsl_runtime = true;
        Stratium::Runtime::Host mismatched_dsl_host;
        Check(!mismatched_dsl_host.Initialize(mismatched_dsl_config),
            "Dubsar mode should reject a Lua main script");
        Check(mismatched_dsl_host.GetLastError().find(".dbs") !=
                  std::string::npos,
            "Dubsar mode mismatch should identify the required source extension");

        Stratium::Runtime::Host traversal_host;
        Stratium::Runtime::HostConfig traversal_config;
        traversal_config.project_root = project_root;
        traversal_config.main_script = "../outside.lua";
        Check(!traversal_host.Initialize(traversal_config),
            "Runtime host should reject a main script outside the project root");
        Check(traversal_host.GetLastError().find("outside") !=
                  std::string::npos,
            "project path escape should be reported explicitly");
        Check(!traversal_host.GetEngine().IsInitialized(),
            "path escape should fail before Engine startup");

        Stratium::Runtime::HostConfig missing_project_config;
        missing_project_config.project_root = project_root / "missing";
        Stratium::Runtime::Host missing_project_host;
        Check(!missing_project_host.Initialize(missing_project_config),
            "Runtime host should reject a missing project directory");
        Check(missing_project_host.GetLastError().find("project root") !=
                  std::string::npos,
            "invalid project root should be reported explicitly");

        std::error_code cleanup_error;
        std::filesystem::remove_all(project_root, cleanup_error);
        Check(!cleanup_error,
            "temporary Runtime project should be removed");
    }

    void TestDslRuntimeBackendAndCapabilities()
    {
        constexpr std::string_view source = R"dsl(
import stratium;
import stratium.entity;

fn init() -> void {
    let spawned = entity.create("Dubsar Runtime Entity");
    let is_alive = stratium.entity.is_alive(spawned);
    if !is_alive {
        stratium.runtime.quit();
    }
    let destroyed = entity.destroy(spawned);
    if !destroyed {
        stratium.runtime.quit();
    }
}
fn update(delta_seconds: f32) -> void {}
fn draw() -> void {}
fn quit() -> void {}
)dsl";
        const auto compilation =
            Stratium::DSL::CompileSource(source, "runtime-test.dbs");
        Check(compilation.Succeeded(),
            "valid Dubsar source should compile before Runtime execution");

        const auto denied_facility = Stratium::DSL::CompileSource(
            "fn init() -> void { io.open(\"secret\"); }",
            "denied-facility.dbs");
        Check(!denied_facility.Succeeded(),
            "Dubsar compilation should reject unrestricted file I/O");

        if (!Stratium::Scripting::ScriptEngine::SupportsDslRuntime()) {
            Stratium::World world;
            Stratium::Scripting::ScriptEngine scripts;
            Stratium::Scripting::ScriptConfig config;
            config.dsl_runtime = true;
            Check(!scripts.Initialize(world, config),
                "PUC Lua must reject DSL Runtime initialization");
            Check(scripts.GetLastError().find("PUC Lua is not supported") !=
                      std::string::npos,
                "PUC Lua rejection should clearly forbid DSL fallback");
            return;
        }

        for (const bool interpreter_only : {false, true}) {
            Stratium::World world;
            Stratium::Scripting::ScriptEngine scripts;
            Stratium::Scripting::ScriptConfig config;
            config.dsl_runtime = true;
            config.disable_luajit_jit = interpreter_only;
            Check(scripts.Initialize(world, config),
                "LuaJIT should initialize the DSL backend in both modes");
            Check(!scripts.Execute("return io", "raw-lua-is-forbidden"),
                "DSL Runtime must reject direct raw Lua execution");
            Check(scripts.LoadApplicationSource(
                      compilation.generated->lua_source, "runtime-test.dbs"),
                "Dubsar Runtime should load generated Lua with its source name");
            Check(scripts.StartApplication(),
                "DSL init callback should execute through the capability table");
            Check(world.GetRegistry().GetAliveEntities().empty(),
                "DSL entity.destroy should remove its created entity");
            Check(scripts.UpdateApplication(1.0f / 60.0f),
                "DSL update callback should run");
            Check(scripts.DrawApplication(),
                "DSL draw callback should run");
            Check(scripts.StopApplication(),
                "DSL quit callback should run");
            scripts.Shutdown();
        }
    }

} // namespace

int main()
{
    TestHostRejectsInvalidLifecycleCalls();
    TestHostValidatesProjectAndMainScriptBeforeStartingServices();
    TestDslRuntimeBackendAndCapabilities();
    std::cout << "Runtime host tests passed.\n";
    return EXIT_SUCCESS;
}