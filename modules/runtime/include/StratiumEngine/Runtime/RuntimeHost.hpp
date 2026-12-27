#pragma once

#include "StratiumEngine/Core/Engine.hpp"
#include "StratiumEngine/Scripting/DubsarRuntime.hpp"
#include "StratiumEngine/Scripting/ScriptEngine.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace Stratium::Runtime {

    namespace Detail {
        class ApplicationBackend;
    }

    struct HostConfig {
        Graphics::RendererConfig renderer;
        EngineTimingConfig timing;
        Scripting::ScriptConfig scripting;
        std::filesystem::path project_root = ".";
        std::filesystem::path main_script = "main.lua";
        std::uint64_t frame_limit = 0;
    };

    class Host {
    public:
        Host();
        ~Host();

        Host(const Host&) = delete;
        Host& operator=(const Host&) = delete;
        Host(Host&&) = delete;
        Host& operator=(Host&&) = delete;

        bool Initialize(const HostConfig& config = {});
        bool Run();
        bool Shutdown();
        void RequestQuit() noexcept;

        bool IsInitialized() const noexcept;
        bool IsRunning() const noexcept;
        Engine& GetEngine() noexcept;
        Scripting::ScriptEngine& GetScriptEngine() noexcept;
        const std::string& GetLastError() const noexcept;

    private:
        struct RuntimeSourceMapLocation {
            std::uint64_t generated_line = 1;
            std::uint64_t source_line = 1;
            std::uint64_t source_column = 1;
        };

        bool PumpFrame();
        void CompleteFrame() noexcept;
        Graphics::FrameResult BeginRenderFrame();
        std::string MapDslError(std::string message) const;
        bool Fail(std::string message);

        Engine m_engine;
        Scripting::ScriptEngine m_scripts;
        Scripting::DubsarRuntime m_dubsar;
        std::unique_ptr<Detail::ApplicationBackend> m_application_backend;
        bool m_initialized = false;
        bool m_running = false;
        bool m_quit_requested = false;
        std::uint64_t m_frame_limit = 0;
        std::uint64_t m_frames_completed = 0;
        std::filesystem::path m_dsl_source_path;
        std::vector<RuntimeSourceMapLocation> m_dsl_source_map;
        std::string m_last_error;
    };

} // namespace Stratium::Runtime