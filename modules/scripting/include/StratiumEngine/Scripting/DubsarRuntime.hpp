#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace Stratium {
    class InputManager;
    class World;
}

namespace Stratium::Scripting {

    struct DubsarServices
    {
        InputManager* input = nullptr;
        std::function<void()> request_quit;
    };

    struct DubsarConfig
    {
        bool disable_luajit_jit = false;
    };

    class DubsarRuntime
    {
    public:
        DubsarRuntime();
        ~DubsarRuntime();

        [[nodiscard]] static bool SupportsDubsarRuntime() noexcept;

        DubsarRuntime(const DubsarRuntime&) = delete;
        DubsarRuntime& operator=(const DubsarRuntime&) = delete;
        DubsarRuntime(DubsarRuntime&&) noexcept;
        DubsarRuntime& operator=(DubsarRuntime&&) noexcept;

        bool Initialize(
            World& world,
            const DubsarServices& services = {},
            const DubsarConfig& config = {});
        bool LoadSource(
            std::string_view generated_lua_source,
            std::string_view chunk_name);
        bool Start();
        bool Update(float delta_seconds);
        bool Draw();
        bool Stop();
        void Shutdown();

        [[nodiscard]] bool IsInitialized() const noexcept;
        [[nodiscard]] bool IsLoaded() const noexcept;
        [[nodiscard]] bool IsStarted() const noexcept;
        [[nodiscard]] const std::string& GetLastError() const noexcept;

    private:
        class Impl;
        std::unique_ptr<Impl> m_impl;
    };

} // namespace Stratium::Scripting
