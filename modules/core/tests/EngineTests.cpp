#include "StratiumEngine/Core/Engine.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>

namespace {

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void TestInvalidTimingConfigurationIsRejectedBeforeStartup()
    {
        Stratium::Engine engine;
        Stratium::EngineTimingConfig timing_config;
        timing_config.fixed_timestep = 0.0f;

        Check(!engine.Initialize({}, timing_config),
            "Engine should reject an invalid timing configuration");
        Check(!engine.IsInitialized(),
            "Engine should remain uninitialized after rejecting timing configuration");
        Check(engine.GetLastError() == "Engine timing configuration contains invalid values.",
            "invalid timing configuration should report an explicit error");
    }

    void TestTickBeforeInitializationReportsError()
    {
        Stratium::Engine engine;

        Check(!engine.Tick(0.0f), "Tick should fail before Engine initialization");
        Check(!engine.IsInitialized(), "Tick should not initialize the Engine");
        Check(engine.GetLastError() == "Engine must be initialized before ticking.",
            "Tick before initialization should report an explicit error");
    }

    void TestSetPausedBeforeInitializationReportsError()
    {
        Stratium::Engine engine;

        Check(!engine.SetPaused(true), "SetPaused should fail before Engine initialization");
        Check(!engine.IsInitialized(), "SetPaused should not initialize the Engine");
        Check(!engine.IsPaused(), "SetPaused should not change pause state before initialization");
        Check(engine.GetLastError() == "Engine must be initialized before changing pause state.",
            "SetPaused before initialization should report an explicit error");
    }

    void TestInvalidAssetRootIsRejectedBeforeSubsystemStartup()
    {
        Stratium::Engine engine;
        Stratium::Assets::AssetManagerConfig assets_config;
        assets_config.root_directory =
            std::filesystem::temp_directory_path() /
            ("StratiumEngineMissingAssets-" + std::to_string(
                std::chrono::steady_clock::now().time_since_epoch().count()));

        Check(!engine.Initialize({}, {}, assets_config),
            "Engine should reject a missing AssetManager root");
        Check(!engine.GetAssets().IsInitialized(),
            "AssetManager should remain uninitialized for an invalid root");
        Check(!engine.IsInitialized(),
            "Engine should remain uninitialized when AssetManager startup fails");
        Check(!engine.GetLastError().empty(),
            "invalid AssetManager root should report an explicit error");
    }

    void TestRendererStartupFailureRollsBackAssetManager()
    {
        const auto asset_root = std::filesystem::temp_directory_path() /
            ("StratiumEngineAssetRollback-" + std::to_string(
                std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(asset_root);

        Stratium::Engine engine;
        Stratium::Graphics::RendererConfig renderer_config;
        renderer_config.window_width = 0;
        const Stratium::Assets::AssetManagerConfig assets_config{asset_root};
        Check(!engine.Initialize(renderer_config, {}, assets_config),
            "Engine should reject invalid renderer dimensions");
        Check(!engine.GetAssets().IsInitialized(),
            "AssetManager should roll back when renderer startup fails");
        Check(!engine.IsInitialized(),
            "Engine should remain uninitialized after renderer startup failure");

        std::error_code cleanup_error;
        std::filesystem::remove_all(asset_root, cleanup_error);
        Check(!cleanup_error, "temporary AssetManager root should be removed");
    }

} // namespace

int main()
{
    TestInvalidTimingConfigurationIsRejectedBeforeStartup();
    TestTickBeforeInitializationReportsError();
    TestSetPausedBeforeInitializationReportsError();
    TestInvalidAssetRootIsRejectedBeforeSubsystemStartup();
    TestRendererStartupFailureRollsBackAssetManager();
    std::cout << "Engine tests passed.\n";
    return EXIT_SUCCESS;
}
