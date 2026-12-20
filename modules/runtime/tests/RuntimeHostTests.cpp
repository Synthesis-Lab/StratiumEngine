#include "StratiumEngine/Runtime/RuntimeHost.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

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

} // namespace

int main()
{
    TestHostRejectsInvalidLifecycleCalls();
    TestHostValidatesProjectAndMainScriptBeforeStartingServices();
    std::cout << "Runtime host tests passed.\n";
    return EXIT_SUCCESS;
}