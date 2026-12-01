#include "StratiumEngine/Scripting/ScriptEngine.hpp"

#include "StratiumEngine/Core/World.hpp"

#include <sol/sol.hpp>

#include <cmath>
#include <filesystem>
#include <utility>

namespace Stratium::Scripting {

    class ScriptEngine::Impl {
    public:
        bool Initialize(World& world, const ScriptConfig& config)
        {
            if (m_initialized) {
                m_last_error = "Scripting engine is already initialized.";
                return false;
            }

            m_lua.open_libraries(sol::lib::base);
            if (config.open_math_library) {
                m_lua.open_libraries(sol::lib::math);
            }
            if (config.open_string_library) {
                m_lua.open_libraries(sol::lib::string);
            }
            if (config.open_table_library) {
                m_lua.open_libraries(sol::lib::table);
            }
            if (config.open_coroutine_library) {
                m_lua.open_libraries(sol::lib::coroutine);
            }

            m_lua["dofile"] = sol::nil;
            m_lua["loadfile"] = sol::nil;
            m_world = &world;
            BindWorldApi();
            m_initialized = true;
            m_last_error.clear();
            return true;
        }

        bool Execute(std::string_view source, std::string_view chunk_name)
        {
            if (!m_initialized) {
                m_last_error = "Scripting engine is not initialized.";
                return false;
            }

            const std::string source_string(source);
            const std::string chunk_string(chunk_name);
            const auto result = m_lua.safe_script(
                source_string,
                sol::script_pass_on_error,
                chunk_string,
                sol::load_mode::text);
            if (!result.valid()) {
                const sol::error error = result;
                m_last_error = error.what();
                return false;
            }
            m_last_error.clear();
            return true;
        }

        bool ExecuteFile(const std::string& path)
        {
            if (!m_initialized) {
                m_last_error = "Scripting engine is not initialized.";
                return false;
            }

            const auto result = m_lua.safe_script_file(
                std::filesystem::path(path).string(),
                sol::script_pass_on_error,
                sol::load_mode::text);
            if (!result.valid()) {
                const sol::error error = result;
                m_last_error = error.what();
                return false;
            }
            m_last_error.clear();
            return true;
        }

        void Shutdown()
        {
            m_lua = sol::state{};
            m_world = nullptr;
            m_initialized = false;
            m_last_error.clear();
        }

        bool IsInitialized() const noexcept
        {
            return m_initialized;
        }

        const std::string& GetLastError() const noexcept
        {
            return m_last_error;
        }

    private:
        void BindWorldApi()
        {
            m_lua.new_usertype<ECS::Entity>(
                "Entity",
                sol::no_constructor,
                "index", sol::readonly(&ECS::Entity::index),
                "generation", sol::readonly(&ECS::Entity::generation),
                sol::meta_function::equal_to,
                [](const ECS::Entity& left, const ECS::Entity& right) {
                    return left == right;
                });

            auto api = m_lua.create_named_table("Stratium");
            api.set_function("create_entity", [this]() {
                return m_world->CreateEntity();
            });
            api.set_function("destroy_entity", [this](ECS::Entity entity) {
                return m_world->DestroyEntity(entity);
            });
            api.set_function(
                "set_position",
                [this](ECS::Entity entity, float x, float y, float z) {
                    if (!m_world->IsAlive(entity) ||
                        !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
                        return false;
                    }
                    auto* transform = m_world->TryGetTransform(entity);
                    if (!transform) {
                        transform = &m_world->AddTransform(entity);
                    }
                    transform->SetLocalPosition({x, y, z});
                    return true;
                });
            api.set_function("get_position", [this](ECS::Entity entity) -> sol::object {
                if (!m_world->IsAlive(entity)) {
                    return sol::make_object(m_lua, sol::nil);
                }
                const auto* transform = m_world->TryGetTransform(entity);
                if (!transform) {
                    return sol::make_object(m_lua, sol::nil);
                }
                const auto& position = transform->GetLocalPosition();
                auto result = m_lua.create_table();
                result["x"] = position.x;
                result["y"] = position.y;
                result["z"] = position.z;
                return sol::make_object(m_lua, result);
            });
        }

        sol::state m_lua;
        World* m_world = nullptr;
        bool m_initialized = false;
        std::string m_last_error;
    };

    ScriptEngine::ScriptEngine() : m_impl(std::make_unique<Impl>()) {}
    ScriptEngine::~ScriptEngine() = default;
    ScriptEngine::ScriptEngine(ScriptEngine&&) noexcept = default;
    ScriptEngine& ScriptEngine::operator=(ScriptEngine&&) noexcept = default;

    bool ScriptEngine::Initialize(World& world, const ScriptConfig& config)
    {
        return m_impl && m_impl->Initialize(world, config);
    }

    bool ScriptEngine::Execute(std::string_view source, std::string_view chunk_name)
    {
        return m_impl && m_impl->Execute(source, chunk_name);
    }

    bool ScriptEngine::ExecuteFile(const std::string& path)
    {
        return m_impl && m_impl->ExecuteFile(path);
    }

    void ScriptEngine::Shutdown()
    {
        if (m_impl) {
            m_impl->Shutdown();
        }
    }

    bool ScriptEngine::IsInitialized() const noexcept
    {
        return m_impl && m_impl->IsInitialized();
    }

    const std::string& ScriptEngine::GetLastError() const noexcept
    {
        static const std::string no_impl_error = "Scripting engine has no runtime instance.";
        return m_impl ? m_impl->GetLastError() : no_impl_error;
    }

} // namespace Stratium::Scripting
