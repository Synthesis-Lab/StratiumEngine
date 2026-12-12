#include "StratiumEngine/Scripting/ScriptEngine.hpp"

#include "StratiumEngine/Core/LuaScriptComponent.hpp"
#include "StratiumEngine/Core/World.hpp"

#include <sol/sol.hpp>

#include <lua.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace Stratium::Scripting {
    namespace {

        constexpr std::size_t MaximumScriptBytes = 1024u * 1024u;
        constexpr int InstructionHookGranularity = 1000;
        constexpr std::uint64_t MaximumInstructionsPerCall = 200'000;
        constexpr auto HotReloadPollInterval = std::chrono::milliseconds{250};

        thread_local std::uint64_t InstructionsRemaining = 0;

        void InstructionBudgetHook(lua_State* state, lua_Debug*)
        {
            if (InstructionsRemaining <=
                static_cast<std::uint64_t>(InstructionHookGranularity)) {
                lua_pushliteral(state, "Lua instruction budget exceeded.");
                lua_error(state);
                return;
            }
            InstructionsRemaining -=
                static_cast<std::uint64_t>(InstructionHookGranularity);
        }

        std::uint64_t MakeEntityKey(ECS::Entity entity)
        {
            return (static_cast<std::uint64_t>(entity.generation) << 32) |
                   static_cast<std::uint64_t>(entity.index);
        }

        bool EntityKeyLess(std::uint64_t left, std::uint64_t right)
        {
            return std::tuple{
                       static_cast<std::uint32_t>(left),
                       static_cast<std::uint32_t>(left >> 32)} <
                   std::tuple{
                       static_cast<std::uint32_t>(right),
                       static_cast<std::uint32_t>(right >> 32)};
        }

        bool IsLuaAssetId(std::string_view asset_id)
        {
            if (!asset_id.starts_with("assets/") ||
                asset_id.size() <= std::string_view{"assets/"}.size() + 4 ||
                asset_id.find('\\') != std::string_view::npos ||
                asset_id.find('\0') != std::string_view::npos) {
                return false;
            }
            const std::filesystem::path relative{
                std::string{asset_id.substr(std::string_view{"assets/"}.size())}};
            auto extension = relative.extension().string();
            std::transform(
                extension.begin(), extension.end(), extension.begin(),
                [](unsigned char character) {
                    return static_cast<char>(std::tolower(character));
                });
            if (extension != ".lua") {
                return false;
            }
            if (relative.is_absolute() || relative.has_root_name()) {
                return false;
            }
            return std::none_of(
                relative.begin(), relative.end(), [](const auto& component) {
                    return component == "." || component == "..";
                });
        }

    } // namespace

    class ScriptEngine::Impl {
    public:
        struct RuntimeInstance {
            ECS::Entity entity;
            std::string asset_id;
            std::filesystem::path path;
            std::filesystem::file_time_type modified_time{};
            std::uintmax_t file_size = 0;
            sol::environment environment;
            sol::protected_function on_start;
            sol::protected_function on_tick;
            sol::protected_function on_update;
            sol::protected_function on_destroy;
            sol::protected_function on_save;
            sol::protected_function on_reload;
            std::string error;
            bool enabled = false;
        };

        bool Initialize(World& world, const ScriptConfig& config)
        {
            if (m_initialized) {
                m_last_error = "Scripting engine is already initialized.";
                return false;
            }
            if (config.open_coroutine_library) {
                m_last_error =
                    "Lua coroutines are disabled because their instruction "
                    "budget cannot be guaranteed.";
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

            m_lua["dofile"] = sol::nil;
            m_lua["loadfile"] = sol::nil;
            m_lua["load"] = sol::nil;
            m_lua["getfenv"] = sol::nil;
            m_lua["setfenv"] = sol::nil;
            m_lua["collectgarbage"] = sol::nil;
            m_lua["package"] = sol::nil;
            m_lua["io"] = sol::nil;
            m_lua["os"] = sol::nil;
            m_lua["debug"] = sol::nil;

            m_world = &world;
            BindTypes();
            m_lua.set_function(
                "_stratium_resolve_module",
                [this](const std::string& name) {
                    return ResolveModule(name);
                });
            const auto require_setup = m_lua.safe_script(R"(
                local resolve_module = _stratium_resolve_module
                require = function(name)
                    if type(name) ~= "string" then
                        error("module name must be a string", 2)
                    end
                    local module, message = resolve_module(name)
                    if module == nil then
                        error(message, 2)
                    end
                    return module
                end
                _stratium_resolve_module = nil
            )", sol::script_pass_on_error, "[Stratium require]");
            if (!require_setup.valid()) {
                m_last_error = ResultError(require_setup);
                return false;
            }
            m_initialized = true;
            m_last_error.clear();
            return true;
        }

        bool InvokeDestroy(RuntimeInstance& instance, std::string& error)
        {
            if (!instance.on_destroy.valid()) {
                return true;
            }
            const auto key = MakeEntityKey(instance.entity);
            if (!m_destroying_entities.insert(key).second) {
                return true;
            }
            const bool succeeded =
                Invoke(instance.on_destroy, instance.entity, 0.0f, error);
            m_destroying_entities.erase(key);
            return succeeded;
        }

        bool Execute(std::string_view source, std::string_view chunk_name)
        {
            if (!m_initialized) {
                m_last_error = "Scripting engine is not initialized.";
                return false;
            }

            const std::string source_string(source);
            const std::string chunk_string(chunk_name);
            const auto result = RunProtected([&]() {
                return m_lua.safe_script(
                    source_string,
                    sol::script_pass_on_error,
                    chunk_string,
                    sol::load_mode::text);
            });
            if (!result) {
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
            std::string source;
            if (!ReadScriptFile(path, source, m_last_error)) {
                return false;
            }
            return Execute(source, path);
        }

        bool StartScripts(const std::filesystem::path& asset_root)
        {
            if (!m_initialized) {
                m_last_error = "Scripting engine is not initialized.";
                return false;
            }
            if (!m_instances.empty()) {
                m_last_error = "World scripts are already running.";
                return false;
            }
            std::error_code filesystem_error;
            m_asset_root = std::filesystem::weakly_canonical(
                asset_root, filesystem_error);
            if (filesystem_error || m_asset_root.empty()) {
                m_last_error = "Could not resolve Lua asset directory: " +
                               filesystem_error.message();
                return false;
            }

            m_last_script_error.clear();
            m_last_error.clear();
            SynchronizeInstances();
            m_last_error.clear();
            m_last_reload_poll = std::chrono::steady_clock::now();
            return true;
        }

        void FixedUpdate(float delta_seconds)
        {
            RunWorldCallbacks(delta_seconds, true);
        }

        void Update(float delta_seconds)
        {
            RunWorldCallbacks(delta_seconds, false);
        }

        bool ReloadChangedScripts()
        {
            if (m_instances.empty()) {
                return true;
            }
            const auto now = std::chrono::steady_clock::now();
            if (now - m_last_reload_poll < HotReloadPollInterval) {
                return true;
            }
            m_last_reload_poll = now;

            std::vector<ECS::Entity> changed;
            for (const auto& [key, instance] : m_instances) {
                (void)key;
                if (instance->path.empty()) {
                    continue;
                }
                std::error_code filesystem_error;
                const auto modified_time =
                    std::filesystem::last_write_time(instance->path, filesystem_error);
                if (filesystem_error) {
                    instance->error =
                        "Could not inspect Lua script for hot reload: " +
                        filesystem_error.message();
                    continue;
                }
                const auto size = std::filesystem::file_size(
                    instance->path, filesystem_error);
                if (filesystem_error) {
                    instance->error =
                        "Could not inspect Lua script size for hot reload: " +
                        filesystem_error.message();
                    continue;
                }
                if (modified_time != instance->modified_time ||
                    size != instance->file_size) {
                    changed.push_back(instance->entity);
                }
            }

            std::string first_reload_error;
            for (const auto entity : changed) {
                if (!ReloadScript(entity)) {
                    if (first_reload_error.empty()) {
                        first_reload_error = m_last_error.empty()
                            ? "One or more Lua scripts could not be reloaded."
                            : m_last_error;
                    }
                }
            }
            if (!first_reload_error.empty()) {
                m_last_error = std::move(first_reload_error);
                return false;
            }
            m_last_error.clear();
            return true;
        }

        bool ReloadScript(ECS::Entity entity)
        {
            const auto found = m_instances.find(MakeEntityKey(entity));
            if (found == m_instances.end()) {
                m_last_error = "The entity has no active Lua script instance.";
                return false;
            }
            auto& current = *found->second;
            auto replacement = std::make_unique<RuntimeInstance>();
            replacement->entity = entity;
            replacement->asset_id = current.asset_id;

            sol::object state = sol::make_object(m_lua, sol::nil);
            if (current.enabled && current.on_save.valid()) {
                m_invoking_entities.insert(MakeEntityKey(entity));
                const auto result = CallProtected(current.on_save, entity);
                if (FinishInvocation(entity)) {
                    m_last_error = "Lua entity was destroyed during on_save.";
                    return false;
                }
                if (!result.valid()) {
                    current.error = ResultError(result);
                    m_last_error = "Lua on_save failed during reload: " + current.error;
                    return false;
                }
                state = result.get<sol::object>();
            }
            if (!LoadInstance(*replacement)) {
                current.error = m_last_error;
                return false;
            }

            auto* component =
                m_world->GetRegistry().TryGet<LuaScriptComponent>(entity);
            if (!component || !component->enabled ||
                component->asset_id != current.asset_id) {
                m_last_error = "Lua Script component changed during hot reload.";
                return false;
            }
            if (replacement->on_reload.valid()) {
                m_invoking_entities.insert(MakeEntityKey(entity));
                const bool reloaded = InvokeReload(
                    replacement->on_reload, entity, state, replacement->error);
                if (FinishInvocation(entity)) {
                    m_last_error = "Lua entity was destroyed during on_reload.";
                    return false;
                }
                if (!reloaded) {
                    current.error =
                        "Lua on_reload failed; previous instance remains active: " +
                        replacement->error;
                    m_last_error = current.error;
                    return false;
                }
            } else {
                m_invoking_entities.insert(MakeEntityKey(entity));
                const bool started = Invoke(
                    replacement->on_start, entity, 0.0f, replacement->error);
                if (FinishInvocation(entity)) {
                    m_last_error = "Lua entity was destroyed during on_start.";
                    return false;
                }
                if (!started) {
                    current.error =
                        "Lua on_start failed after reload; previous instance remains active: " +
                        replacement->error;
                    m_last_error = current.error;
                    return false;
                }
            }
            replacement->enabled = true;
            found->second = std::move(replacement);
            m_last_error.clear();
            return true;
        }

        void StopScripts()
        {
            std::vector<std::uint64_t> keys;
            keys.reserve(m_instances.size());
            for (const auto& [key, instance] : m_instances) {
                (void)instance;
                keys.push_back(key);
            }
            std::sort(keys.begin(), keys.end(), EntityKeyLess);
            for (const auto key : keys) {
                RetireInstance(key);
            }
            m_instances.clear();
            m_asset_root.clear();
            m_last_script_error.clear();
        }

        std::string_view GetScriptError(ECS::Entity entity) const noexcept
        {
            const auto found = m_instances.find(MakeEntityKey(entity));
            return found == m_instances.end()
                ? std::string_view{}
                : std::string_view{found->second->error};
        }

        void Shutdown()
        {
            StopScripts();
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
        template <typename Callback>
        bool RunProtected(Callback&& callback)
        {
            auto* lua_state = m_lua.lua_state();
            InstructionsRemaining = MaximumInstructionsPerCall;
            lua_sethook(
                lua_state, &InstructionBudgetHook, LUA_MASKCOUNT,
                InstructionHookGranularity);
            const auto result = callback();
            lua_sethook(lua_state, nullptr, 0, 0);
            InstructionsRemaining = 0;
            if (!result.valid()) {
                m_last_error = ResultError(result);
                return false;
            }
            return true;
        }

        sol::protected_function_result CallProtected(
            sol::protected_function& function, ECS::Entity entity)
        {
            auto* lua_state = m_lua.lua_state();
            InstructionsRemaining = MaximumInstructionsPerCall;
            lua_sethook(
                lua_state, &InstructionBudgetHook, LUA_MASKCOUNT,
                InstructionHookGranularity);
            auto result = function(entity);
            lua_sethook(lua_state, nullptr, 0, 0);
            InstructionsRemaining = 0;
            return result;
        }

        std::string ResultError(const sol::protected_function_result& result)
        {
            const sol::error error = result;
            return error.what();
        }

        std::tuple<sol::object, std::string> ResolveModule(
            const std::string& name)
        {
            if (!m_world) {
                return {
                    sol::make_object(m_lua, sol::nil),
                    "Stratium modules require an active World."};
            }
            if (name == "stratium") {
                return {
                    sol::make_object(m_lua, CreateStratiumModule()), {}};
            }
            if (name == "stratium.entity") {
                return {
                    sol::make_object(m_lua, CreateEntityModule()), {}};
            }
            if (name == "stratium.transform") {
                return {
                    sol::make_object(m_lua, CreateTransformModule()), {}};
            }
            if (name == "stratium.math") {
                return {
                    sol::make_object(m_lua, CreateMathModule()), {}};
            }
            return {
                sol::make_object(m_lua, sol::nil),
                "Lua module is not allowlisted: " + name};
        }

        sol::table CreateEntityModule()
        {
            auto module = m_lua.create_table();
            module.set_function("create", [this](const std::string& name) {
                return m_world->CreateEntity(name);
            });
            module.set_function("destroy", [this](ECS::Entity entity) {
                return DestroyEntityFromScript(entity);
            });
            module.set_function("is_alive", [this](ECS::Entity entity) {
                return m_world->IsAlive(entity);
            });
            return module;
        }

        sol::table CreateTransformModule()
        {
            auto module = m_lua.create_table();
            module.set_function(
                "get_position", [this](ECS::Entity entity) -> sol::object {
                    if (!m_world->IsAlive(entity)) {
                        return sol::make_object(m_lua, sol::nil);
                    }
                    const auto* transform = m_world->TryGetTransform(entity);
                    return transform
                        ? sol::make_object(
                              m_lua, transform->GetLocalPosition())
                        : sol::make_object(m_lua, sol::nil);
                });
            module.set_function(
                "set_position",
                [this](ECS::Entity entity, const glm::vec3& position) {
                    if (!m_world->IsAlive(entity) ||
                        !std::isfinite(position.x) ||
                        !std::isfinite(position.y) ||
                        !std::isfinite(position.z)) {
                        return false;
                    }
                    auto* transform = m_world->TryGetTransform(entity);
                    if (!transform) {
                        transform = &m_world->AddTransform(entity);
                    }
                    transform->SetLocalPosition(position);
                    return true;
                });
            return module;
        }

        sol::table CreateMathModule()
        {
            auto module = m_lua.create_table();
            module.set_function(
                "vec3", [](float x, float y, float z) {
                    return glm::vec3{x, y, z};
                });
            return module;
        }

        sol::table CreateStratiumModule()
        {
            auto module = m_lua.create_table();
            module["Entity"] = CreateEntityModule();
            module["Transform"] = CreateTransformModule();
            module["Math"] = CreateMathModule();
            return module;
        }

        void BindTypes()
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
            m_lua.new_usertype<glm::vec3>(
                "Vec3",
                sol::constructors<glm::vec3(), glm::vec3(float, float, float)>(),
                "x", &glm::vec3::x,
                "y", &glm::vec3::y,
                "z", &glm::vec3::z);
        }

        bool GetCallback(
            sol::environment& environment, const char* name,
            sol::protected_function& function, std::string& error)
        {
            const sol::object callback = environment[name];
            if (callback == sol::nil) {
                function = sol::protected_function{};
                return true;
            }
            if (!callback.is<sol::function>()) {
                error = std::string{"Lua callback '"} + name +
                        "' must be a function.";
                return false;
            }
            function = callback.as<sol::protected_function>();
            return true;
        }

        bool Invoke(
            sol::protected_function& function, ECS::Entity entity,
            float delta_seconds, std::string& error)
        {
            if (!function.valid()) {
                return true;
            }
            auto* lua_state = m_lua.lua_state();
            InstructionsRemaining = MaximumInstructionsPerCall;
            lua_sethook(
                lua_state, &InstructionBudgetHook, LUA_MASKCOUNT,
                InstructionHookGranularity);
            const auto result = function(entity, delta_seconds);
            lua_sethook(lua_state, nullptr, 0, 0);
            InstructionsRemaining = 0;
            if (!result.valid()) {
                error = ResultError(result);
                return false;
            }
            return true;
        }

        bool InvokeReload(
            sol::protected_function& function, ECS::Entity entity,
            const sol::object& state, std::string& error)
        {
            auto* lua_state = m_lua.lua_state();
            InstructionsRemaining = MaximumInstructionsPerCall;
            lua_sethook(
                lua_state, &InstructionBudgetHook, LUA_MASKCOUNT,
                InstructionHookGranularity);
            const auto result = function(entity, state);
            lua_sethook(lua_state, nullptr, 0, 0);
            InstructionsRemaining = 0;
            if (!result.valid()) {
                error = ResultError(result);
                return false;
            }
            return true;
        }

        bool DestroyEntityFromScript(ECS::Entity entity)
        {
            if (!m_world || !m_world->IsAlive(entity)) {
                return false;
            }
            const auto key = MakeEntityKey(entity);
            if (m_destroying_entities.contains(key)) {
                return false;
            }
            if (m_invoking_entities.contains(key)) {
                m_pending_destroy_entities.insert(key);
                return true;
            }
            return DestroyEntityNow(entity);
        }

        bool FinishInvocation(ECS::Entity entity)
        {
            const auto key = MakeEntityKey(entity);
            m_invoking_entities.erase(key);
            if (m_pending_destroy_entities.erase(key) == 0) {
                return false;
            }
            DestroyEntityNow(entity);
            return true;
        }

        bool DestroyEntityNow(ECS::Entity entity)
        {
            if (!m_world || !m_world->IsAlive(entity)) {
                return false;
            }
            const auto key = MakeEntityKey(entity);
            const auto found = m_instances.find(key);
            if (found != m_instances.end()) {
                auto instance = std::move(found->second);
                m_instances.erase(found);
                if (!InvokeDestroy(*instance, instance->error)) {
                    m_last_script_error = instance->error;
                }
            }
            return m_world->DestroyEntity(entity);
        }

        void RetireInstance(std::uint64_t key)
        {
            const auto found = m_instances.find(key);
            if (found == m_instances.end()) {
                return;
            }
            auto instance = std::move(found->second);
            m_instances.erase(found);
            if (m_world && m_world->IsAlive(instance->entity)) {
                std::string error;
                if (!InvokeDestroy(*instance, error)) {
                    instance->error = std::move(error);
                    if (m_last_script_error.empty()) {
                        m_last_script_error = instance->error;
                    }
                }
            }
        }

        void StartInstance(ECS::Entity entity, std::string asset_id)
        {
            const auto key = MakeEntityKey(entity);
            auto instance = std::make_unique<RuntimeInstance>();
            instance->entity = entity;
            instance->asset_id = std::move(asset_id);
            if (!LoadInstance(*instance)) {
                instance->error = m_last_error;
                instance->enabled = false;
                if (m_last_script_error.empty()) {
                    m_last_script_error = instance->error;
                }
                m_instances.insert_or_assign(key, std::move(instance));
                return;
            }

            instance->enabled = true;
            m_instances.insert_or_assign(key, std::move(instance));
            auto& active_instance = *m_instances.at(key);
            m_invoking_entities.insert(key);
            const bool started = Invoke(
                active_instance.on_start, entity, 0.0f, active_instance.error);
            m_invoking_entities.erase(key);
            if (m_pending_destroy_entities.erase(key) != 0) {
                DestroyEntityNow(entity);
                return;
            }
            if (!started) {
                active_instance.enabled = false;
                if (m_last_script_error.empty()) {
                    m_last_script_error = active_instance.error;
                }
            }
        }

        void SynchronizeInstances()
        {
            struct ScriptBinding {
                ECS::Entity entity;
                std::string asset_id;
            };
            std::vector<ScriptBinding> scripts;
            m_world->GetRegistry().Each<LuaScriptComponent>(
                [&scripts](ECS::Entity entity, LuaScriptComponent& component) {
                    if (component.enabled) {
                        scripts.push_back({entity, component.asset_id});
                    }
                });
            std::sort(
                scripts.begin(), scripts.end(),
                [](const ScriptBinding& left, const ScriptBinding& right) {
                    return std::tuple{left.entity.index, left.entity.generation} <
                           std::tuple{right.entity.index, right.entity.generation};
                });

            std::vector<std::uint64_t> stale_instances;
            stale_instances.reserve(m_instances.size());
            for (const auto& [key, instance] : m_instances) {
                const auto* component =
                    m_world->GetRegistry().TryGet<LuaScriptComponent>(
                        instance->entity);
                if (!component || !component->enabled ||
                    component->asset_id != instance->asset_id) {
                    stale_instances.push_back(key);
                }
            }
            std::sort(
                stale_instances.begin(), stale_instances.end(), EntityKeyLess);
            for (const auto key : stale_instances) {
                RetireInstance(key);
            }

            for (const auto& script : scripts) {
                if (!m_world->IsAlive(script.entity)) {
                    continue;
                }
                const auto key = MakeEntityKey(script.entity);
                if (!m_instances.contains(key)) {
                    StartInstance(script.entity, script.asset_id);
                }
            }
        }

        bool ResolveAssetPath(
            std::string_view asset_id, std::filesystem::path& path,
            std::string& error) const
        {
            if (!IsLuaAssetId(asset_id)) {
                error = "Lua Script asset ID must be a safe project-relative .lua path.";
                return false;
            }
            const auto relative =
                std::filesystem::path(std::string{asset_id.substr(7)});
            std::error_code filesystem_error;
            path = std::filesystem::weakly_canonical(
                m_asset_root / relative, filesystem_error);
            if (filesystem_error) {
                error = "Could not resolve Lua script path: " +
                        filesystem_error.message();
                return false;
            }
            const auto contained = path.lexically_relative(m_asset_root);
            if (contained.empty() || contained.is_absolute() ||
                *contained.begin() == "..") {
                error = "Lua Script path resolves outside the project assets directory.";
                return false;
            }
            return true;
        }

        bool LoadInstance(RuntimeInstance& instance)
        {
            std::string error;
            if (!ResolveAssetPath(instance.asset_id, instance.path, error)) {
                m_last_error = std::move(error);
                return false;
            }
            std::string source;
            if (!ReadScriptFile(instance.path, source, error)) {
                m_last_error = std::move(error);
                return false;
            }
            std::error_code filesystem_error;
            instance.modified_time =
                std::filesystem::last_write_time(instance.path, filesystem_error);
            if (filesystem_error) {
                m_last_error = "Could not inspect Lua script timestamp: " +
                               filesystem_error.message();
                return false;
            }
            instance.file_size =
                std::filesystem::file_size(instance.path, filesystem_error);
            if (filesystem_error) {
                m_last_error = "Could not inspect Lua script size: " +
                               filesystem_error.message();
                return false;
            }

            instance.environment =
                sol::environment(m_lua, sol::create, m_lua.globals());
            instance.environment["_G"] = instance.environment;
            instance.environment["require"] = m_lua["require"];
            for (const char* library : {"math", "string", "table"}) {
                const sol::table global_library = m_lua[library];
                if (!global_library.valid()) {
                    continue;
                }
                auto local_library = m_lua.create_table();
                for (const auto& entry : global_library) {
                    local_library[entry.first] = entry.second;
                }
                instance.environment[library] = std::move(local_library);
            }

            const std::string chunk_name = "@" + instance.path.string();
            if (!RunProtected([&]() {
                    return m_lua.safe_script(
                        source,
                        instance.environment,
                        sol::script_pass_on_error,
                        chunk_name,
                        sol::load_mode::text);
                })) {
                return false;
            }

            if (!GetCallback(instance.environment, "on_start",
                             instance.on_start, error) ||
                !GetCallback(instance.environment, "on_tick",
                             instance.on_tick, error) ||
                !GetCallback(instance.environment, "on_update",
                             instance.on_update, error) ||
                !GetCallback(instance.environment, "on_destroy",
                             instance.on_destroy, error) ||
                !GetCallback(instance.environment, "on_save",
                             instance.on_save, error) ||
                !GetCallback(instance.environment, "on_reload",
                             instance.on_reload, error)) {
                m_last_error = std::move(error);
                return false;
            }
            return true;
        }

        static bool ReadScriptFile(
            const std::filesystem::path& path, std::string& source,
            std::string& error)
        {
            std::error_code filesystem_error;
            const auto size = std::filesystem::file_size(path, filesystem_error);
            if (filesystem_error) {
                error = "Could not inspect Lua script file: " +
                        filesystem_error.message();
                return false;
            }
            if (size > MaximumScriptBytes) {
                error = "Lua script exceeds the 1 MiB execution limit.";
                return false;
            }
            std::ifstream file(path, std::ios::binary);
            if (!file) {
                error = "Could not open Lua script file: " + path.string();
                return false;
            }
            source.assign(
                std::istreambuf_iterator<char>{file},
                std::istreambuf_iterator<char>{});
            if (file.bad()) {
                error = "Could not read Lua script file: " + path.string();
                return false;
            }
            if (source.size() > MaximumScriptBytes) {
                error = "Lua script exceeds the 1 MiB execution limit.";
                return false;
            }
            return true;
        }

        void RunWorldCallbacks(float delta_seconds, bool fixed_update)
        {
            if (!m_initialized || !m_world || !std::isfinite(delta_seconds) ||
                delta_seconds < 0.0f) {
                return;
            }
            SynchronizeInstances();
            std::vector<std::uint64_t> keys;
            keys.reserve(m_instances.size());
            for (const auto& [key, instance] : m_instances) {
                (void)instance;
                keys.push_back(key);
            }
            std::sort(keys.begin(), keys.end(), EntityKeyLess);
            for (const auto key : keys) {
                const auto found = m_instances.find(key);
                if (found == m_instances.end()) {
                    continue;
                }
                auto& instance = *found->second;
                if (!m_world->IsAlive(instance.entity)) {
                    m_instances.erase(found);
                    continue;
                }
                const auto* component =
                    m_world->GetRegistry().TryGet<LuaScriptComponent>(
                        instance.entity);
                if (!component ||
                    !component->enabled ||
                    component->asset_id != instance.asset_id) {
                    auto retired_instance = std::move(found->second);
                    m_instances.erase(found);
                    if (retired_instance->on_destroy.valid()) {
                        std::string destroy_error;
                        if (!InvokeDestroy(*retired_instance, destroy_error)) {
                            retired_instance->error = std::move(destroy_error);
                        }
                    }
                    continue;
                }
                if (!instance.enabled) {
                    continue;
                }
                auto& callback = fixed_update
                    ? instance.on_tick
                    : instance.on_update;
                m_invoking_entities.insert(key);
                const bool callback_succeeded =
                    Invoke(callback, instance.entity, delta_seconds,
                           instance.error);
                m_invoking_entities.erase(key);
                if (m_pending_destroy_entities.erase(key) != 0) {
                    DestroyEntityNow(instance.entity);
                    continue;
                }
                if (!callback_succeeded) {
                    instance.enabled = false;
                    if (m_last_script_error.empty()) {
                        m_last_script_error = instance.error;
                    }
                }
            }
        }

        sol::state m_lua;
        World* m_world = nullptr;
        std::filesystem::path m_asset_root;
        std::unordered_map<std::uint64_t, std::unique_ptr<RuntimeInstance>>
            m_instances;
        std::unordered_set<std::uint64_t> m_destroying_entities;
        std::unordered_set<std::uint64_t> m_invoking_entities;
        std::unordered_set<std::uint64_t> m_pending_destroy_entities;
        std::chrono::steady_clock::time_point m_last_reload_poll{};
        bool m_initialized = false;
        std::string m_last_error;
        std::string m_last_script_error;
    };

    ScriptEngine::ScriptEngine() : m_impl(std::make_unique<Impl>()) {}
    ScriptEngine::~ScriptEngine()
    {
        Shutdown();
    }
    ScriptEngine::ScriptEngine(ScriptEngine&&) noexcept = default;
    ScriptEngine& ScriptEngine::operator=(ScriptEngine&& other) noexcept
    {
        if (this != &other) {
            Shutdown();
            m_impl = std::move(other.m_impl);
        }
        return *this;
    }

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

    bool ScriptEngine::StartScripts(const std::filesystem::path& asset_root)
    {
        return m_impl && m_impl->StartScripts(asset_root);
    }

    void ScriptEngine::FixedUpdate(float delta_seconds)
    {
        if (m_impl) {
            m_impl->FixedUpdate(delta_seconds);
        }
    }

    void ScriptEngine::Update(float delta_seconds)
    {
        if (m_impl) {
            m_impl->Update(delta_seconds);
        }
    }

    bool ScriptEngine::ReloadChangedScripts()
    {
        return m_impl && m_impl->ReloadChangedScripts();
    }

    bool ScriptEngine::ReloadScript(ECS::Entity entity)
    {
        return m_impl && m_impl->ReloadScript(entity);
    }

    void ScriptEngine::StopScripts()
    {
        if (m_impl) {
            m_impl->StopScripts();
        }
    }

    std::string_view ScriptEngine::GetScriptError(ECS::Entity entity) const noexcept
    {
        return m_impl
            ? m_impl->GetScriptError(entity)
            : std::string_view{"Scripting engine has no runtime instance."};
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
