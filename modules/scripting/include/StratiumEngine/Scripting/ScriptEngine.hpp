#pragma once

#include <memory>
#include <filesystem>
#include <string>
#include <string_view>

namespace Stratium::ECS {
    struct Entity;
}

namespace Stratium {
    class World;
}

namespace Stratium::Scripting {

    struct ScriptConfig {
        bool open_math_library = true;
        bool open_string_library = true;
        bool open_table_library = true;
        bool open_coroutine_library = false;
    };

    class ScriptEngine {
    public:
        ScriptEngine();
        ~ScriptEngine();

        ScriptEngine(const ScriptEngine&) = delete;
        ScriptEngine& operator=(const ScriptEngine&) = delete;
        ScriptEngine(ScriptEngine&&) noexcept;
        ScriptEngine& operator=(ScriptEngine&&) noexcept;

        bool Initialize(World& world, const ScriptConfig& config = {});
        bool Execute(std::string_view source, std::string_view chunk_name = "[string]");
        bool ExecuteFile(const std::string& path);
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
