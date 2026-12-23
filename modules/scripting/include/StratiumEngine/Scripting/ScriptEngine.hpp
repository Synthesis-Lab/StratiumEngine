#pragma once

#include <memory>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>

namespace Stratium::ECS {
    struct Entity;
}

namespace Stratium {
    class World;
    class InputManager;
    namespace Assets {
        class AssetManager;
    }
    namespace Audio {
        class AudioEngine;
    }
    namespace Graphics {
        class Renderer;
    }
    namespace Physics {
        class PhysicsWorld;
        class Physics2DWorld;
    }
}

namespace Stratium::Scripting {

    struct ScriptServices {
        InputManager* input = nullptr;
        Assets::AssetManager* assets = nullptr;
        Audio::AudioEngine* audio = nullptr;
        Graphics::Renderer* graphics = nullptr;
        Physics::PhysicsWorld* physics = nullptr;
        Physics::Physics2DWorld* physics_2d = nullptr;
        std::function<void()> request_quit;
    };

    struct ScriptConfig {
        bool open_math_library = true;
        bool open_string_library = true;
        bool open_table_library = true;
        bool open_coroutine_library = false;
        bool dsl_runtime = false;
        bool disable_luajit_jit = false;
    };

    class ScriptEngine {
    public:
        ScriptEngine();
        ~ScriptEngine();

        [[nodiscard]] static bool SupportsDslRuntime() noexcept;

        ScriptEngine(const ScriptEngine&) = delete;
        ScriptEngine& operator=(const ScriptEngine&) = delete;
        ScriptEngine(ScriptEngine&&) noexcept;
        ScriptEngine& operator=(ScriptEngine&&) noexcept;

        bool Initialize(World& world, const ScriptConfig& config = {});
        bool Initialize(
            World& world, const ScriptServices& services,
            const ScriptConfig& config = {});
        bool Execute(std::string_view source, std::string_view chunk_name = "[string]");
        bool ExecuteFile(const std::string& path);
        bool LoadApplicationFile(const std::filesystem::path& path);
        bool LoadApplicationSource(
            std::string_view source, std::string_view chunk_name);
        bool StartApplication();
        bool UpdateApplication(float delta_seconds);
        bool DrawApplication();
        bool StopApplication();
        bool StartScripts(const std::filesystem::path& asset_root);
        void FixedUpdate(float delta_seconds);
        void Update(float delta_seconds);
        bool ReloadChangedScripts();
        bool ReloadScript(ECS::Entity entity);
        void StopScripts();
        std::string_view GetScriptError(ECS::Entity entity) const noexcept;
        void Shutdown();

        bool IsInitialized() const noexcept;
        const std::string& GetLastError() const noexcept;

    private:
        class Impl;
        std::unique_ptr<Impl> m_impl;
    };

} // namespace Stratium::Scripting
