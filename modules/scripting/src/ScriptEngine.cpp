#include "StratiumEngine/Scripting/ScriptEngine.hpp"

#include "StratiumEngine/Assets/AnimationSampler.hpp"
#include "StratiumEngine/Assets/AssetManager.hpp"
#include "StratiumEngine/Assets/GltfImporter.hpp"
#include "StratiumEngine/Assets/ModelAsset.hpp"
#include "StratiumEngine/Audio/AudioEngine.hpp"
#include "StratiumEngine/Core/LuaScriptComponent.hpp"
#include "StratiumEngine/Core/RigidBody.hpp"
#include "StratiumEngine/Core/RigidBody2D.hpp"
#include "StratiumEngine/Core/World.hpp"
#include "StratiumEngine/ECS/DeferredCommands.hpp"
#include "StratiumEngine/Graphics/MeshRender.hpp"
#include "StratiumEngine/Graphics/MeshRender2D.hpp"
#include "StratiumEngine/Graphics/Renderer.hpp"
#include "StratiumEngine/Graphics/SceneComponents.hpp"
#include "StratiumEngine/Graphics/SpriteSheet.hpp"
#include "StratiumEngine/Input/InputManager.hpp"
#include "StratiumEngine/Physics/Physics2DWorld.hpp"
#include "StratiumEngine/Physics/PhysicsWorld.hpp"
#include "LuaHeapAllocator.hpp"

#include <sol/sol.hpp>

#include <SDL3/SDL.h>
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/matrix_decompose.hpp>
#undef GLM_ENABLE_EXPERIMENTAL
#include <lua.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace Stratium::Scripting {
    namespace {

        constexpr std::size_t MaximumScriptBytes = 1024u * 1024u;
        constexpr std::size_t LuaHeapQuotaBytes = 64u * 1024u * 1024u;
        constexpr std::size_t LuaEnvironmentReserveBytes = 256u * 1024u;
        constexpr int InstructionHookGranularity = 1000;
        constexpr std::uint64_t MaximumInstructionsPerCall = 200'000;
        constexpr std::uintmax_t MaximumScriptReadableAssetBytes = 1024u * 1024u;
        constexpr std::uintmax_t MaximumScriptAudioAssetBytes = 128u * 1024u * 1024u;
        constexpr std::uintmax_t MaximumScriptModelAssetBytes =
            256u * 1024u * 1024u;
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
            sol::protected_function on_collision;
            std::string error;
            bool enabled = false;
        };

        struct ModelResource {
            std::string source_asset_id;
            Assets::ModelAsset asset;
            std::vector<Graphics::TextureHandle> textures;
        };

        struct ModelPrimitiveInstance {
            std::uint32_t node_index = Assets::InvalidModelIndex;
            std::uint32_t primitive_index = Assets::InvalidModelIndex;
            ECS::Entity entity;
            Graphics::MeshHandle mesh;
            bool needs_deformation = false;
        };

        struct ModelInstance {
            std::uint64_t resource_id = 0;
            ECS::Entity root;
            std::vector<ECS::Entity> node_entities;
            std::vector<ECS::Entity> owned_entities;
            std::vector<ModelPrimitiveInstance> primitives;
            std::optional<std::uint32_t> animation_index;
            float animation_time = 0.0f;
            bool looping = true;
            bool playing = false;
            bool reset_pose = false;
        };

        bool Initialize(
            World& world, const ScriptServices& services,
            const ScriptConfig& config)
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
            m_services = services;
            if (m_services.assets && m_services.assets->IsInitialized()) {
                m_asset_root = m_services.assets->GetRootDirectory();
            }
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
                Invoke(
                    instance.on_destroy, instance.entity, instance.asset_id,
                    0.0f,
                    "on_destroy", error);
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

        bool LoadApplicationFile(const std::filesystem::path& path)
        {
            if (!m_initialized) {
                m_last_error = "Scripting engine is not initialized.";
                return false;
            }
            if (m_application_loaded) {
                m_last_error = "Lua application is already loaded.";
                return false;
            }
            if (!ExecuteFile(path.string())) {
                return false;
            }

            if (!CaptureApplicationCallback("init", m_application_init) ||
                !CaptureApplicationCallback("update", m_application_update) ||
                !CaptureApplicationCallback("draw", m_application_draw) ||
                !CaptureApplicationCallback("quit", m_application_quit)) {
                ResetApplicationCallbacks();
                return false;
            }
            m_application_loaded = true;
            m_last_error.clear();
            return true;
        }

        bool StartApplication()
        {
            if (!m_initialized) {
                m_last_error = "Scripting engine is not initialized.";
                return false;
            }
            if (!m_application_loaded) {
                m_last_error = "Lua application must be loaded before starting.";
                return false;
            }
            if (m_application_started) {
                m_last_error = "Lua application is already started.";
                return false;
            }
            if (!InvokeApplicationCallback(m_application_init, "init")) {
                return false;
            }
            m_application_started = true;
            m_last_error.clear();
            return true;
        }

        bool UpdateApplication(float delta_seconds)
        {
            if (!IsApplicationStarted()) {
                return false;
            }
            if (!std::isfinite(delta_seconds) || delta_seconds < 0.0f) {
                m_last_error =
                    "Lua application update delta must be finite and non-negative.";
                return false;
            }
            if (!InvokeApplicationCallback(
                    m_application_update, "update", delta_seconds)) {
                return false;
            }
            std::string update_error;
            if (!UpdateModelInstances(delta_seconds, update_error)) {
                m_last_error = "Runtime model update failed: " + update_error;
                return false;
            }
            m_last_error.clear();
            return true;
        }

        bool DrawApplication()
        {
            if (!IsApplicationStarted()) {
                return false;
            }
            return InvokeApplicationCallback(m_application_draw, "draw");
        }

        bool StopApplication()
        {
            if (!m_initialized) {
                m_last_error = "Scripting engine is not initialized.";
                return false;
            }
            if (!m_application_loaded) {
                std::string cleanup_error;
                if (!DestroyAllModelInstances(cleanup_error)) {
                    m_last_error = "Could not stop Runtime model instances: " +
                        cleanup_error;
                    return false;
                }
                m_last_error.clear();
                return true;
            }

            const bool should_invoke_quit = m_application_started;
            m_application_started = false;
            const bool callback_succeeded = !should_invoke_quit ||
                InvokeApplicationCallback(m_application_quit, "quit");
            std::string stop_error = callback_succeeded
                ? std::string{}
                : m_last_error;
            std::string cleanup_error;
            const bool cleanup_succeeded =
                DestroyAllModelInstances(cleanup_error);
            if (!cleanup_succeeded) {
                if (!stop_error.empty()) {
                    stop_error += " ";
                }
                stop_error += "Could not stop Runtime model instances: " +
                    cleanup_error;
            }
            ResetApplicationCallbacks();
            if (callback_succeeded && cleanup_succeeded) {
                m_last_error.clear();
            } else {
                m_last_error = std::move(stop_error);
            }
            return callback_succeeded && cleanup_succeeded;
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

            m_scripts_running = true;
            m_last_script_error.clear();
            m_last_error.clear();
            SynchronizeInstances();
            m_last_error.clear();
            m_last_reload_poll = std::chrono::steady_clock::now();
            return true;
        }

        void FixedUpdate(float delta_seconds)
        {
            if (!m_scripts_running || !std::isfinite(delta_seconds) ||
                delta_seconds < 0.0f) {
                return;
            }
            SynchronizeInstances();
            DispatchPhysicsEvents();
            RunWorldCallbacks(delta_seconds, true);
            FlushDeferredCommands();
        }

        void Update(float delta_seconds)
        {
            RunWorldCallbacks(delta_seconds, false);
            FlushDeferredCommands();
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
            std::string first_reload_error;
            for (const auto& [key, instance] : m_instances) {
                (void)key;
                if (instance->path.empty()) {
                    continue;
                }
                std::error_code filesystem_error;
                const auto modified_time =
                    std::filesystem::last_write_time(instance->path, filesystem_error);
                if (filesystem_error) {
                    instance->error = ContextualError(
                        *instance, "hot-reload",
                        "Could not inspect Lua script for hot reload: " +
                        filesystem_error.message());
                    if (first_reload_error.empty()) {
                        first_reload_error = instance->error;
                    }
                    continue;
                }
                const auto size = std::filesystem::file_size(
                    instance->path, filesystem_error);
                if (filesystem_error) {
                    instance->error = ContextualError(
                        *instance, "hot-reload",
                        "Could not inspect Lua script size for hot reload: " +
                        filesystem_error.message());
                    if (first_reload_error.empty()) {
                        first_reload_error = instance->error;
                    }
                    continue;
                }
                if (modified_time != instance->modified_time ||
                    size != instance->file_size) {
                    changed.push_back(instance->entity);
                }
            }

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
                    m_last_error = ContextualError(
                        replacement->asset_id, entity, "hot-reload/on_save",
                        "Lua entity was destroyed during on_save.");
                    return false;
                }
                if (!result.valid()) {
                    current.error = ContextualError(
                        current, "hot-reload/on_save", ResultError(result));
                    m_last_error = current.error;
                    return false;
                }
                state = result.get<sol::object>();
            }
            if (!LoadInstance(*replacement)) {
                current.error = ContextualError(
                    current, "hot-reload/load", m_last_error);
                m_last_error = current.error;
                return false;
            }

            auto* component =
                m_world->GetRegistry().TryGet<LuaScriptComponent>(entity);
            if (!component || !component->enabled ||
                component->asset_id != current.asset_id) {
                m_last_error = ContextualError(
                    current, "hot-reload",
                    "Lua Script component changed during hot reload.");
                return false;
            }
            if (replacement->on_reload.valid()) {
                m_invoking_entities.insert(MakeEntityKey(entity));
                const bool reloaded = InvokeReload(
                    replacement->on_reload, entity, replacement->asset_id, state,
                    "hot-reload/on_reload", replacement->error);
                if (FinishInvocation(entity)) {
                    m_last_error = ContextualError(
                        *replacement, "hot-reload/on_reload",
                        "Lua entity was destroyed during on_reload.");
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
                    replacement->on_start, entity, replacement->asset_id,
                    0.0f,
                    "hot-reload/on_start", replacement->error);
                if (FinishInvocation(entity)) {
                    m_last_error = ContextualError(
                        *replacement, "hot-reload/on_start",
                        "Lua entity was destroyed during on_start.");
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
            UnloadAudioSounds();
            m_asset_root.clear();
            m_scripts_running = false;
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
            std::string shutdown_error;
            if (m_application_loaded && m_application_started &&
                !StopApplication()) {
                shutdown_error = m_last_error;
            }
            ResetApplicationCallbacks();
            StopScripts();
            std::string cleanup_error;
            if (!DestroyAllModelInstances(cleanup_error) &&
                shutdown_error.empty()) {
                shutdown_error = cleanup_error;
            }
            if (!DestroyAllModelTextures(cleanup_error) &&
                shutdown_error.empty()) {
                shutdown_error = cleanup_error;
            }
            m_lua = sol::state{};
            m_heap_allocator.ClearQuotaExceeded();
            m_lua = sol::state{
                sol::default_at_panic, Detail::LuaHeapAllocator::Reallocate,
                &m_heap_allocator};
            m_world = nullptr;
            m_services = {};
            m_initialized = false;
            m_last_error = std::move(shutdown_error);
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
            m_heap_allocator.ClearQuotaExceeded();
            InstructionsRemaining = MaximumInstructionsPerCall;
            lua_sethook(
                lua_state, &InstructionBudgetHook, LUA_MASKCOUNT,
                InstructionHookGranularity);
            const auto result = callback();
            lua_sethook(lua_state, nullptr, 0, 0);
            InstructionsRemaining = 0;
            if (!result.valid()) {
                m_last_error = ResultError(result);
                m_heap_allocator.ClearQuotaExceeded();
                return false;
            }
            m_heap_allocator.ClearQuotaExceeded();
            return true;
        }

        bool CaptureApplicationCallback(
            const char* name, sol::protected_function& function)
        {
            const sol::object callback = m_lua.globals()[name];
            if (callback == sol::nil) {
                function = sol::protected_function{};
                return true;
            }
            if (!callback.is<sol::function>()) {
                m_last_error = std::string{"Lua application callback '"} +
                    name + "' must be a function.";
                return false;
            }
            function = callback.as<sol::protected_function>();
            return true;
        }

        bool InvokeApplicationCallback(
            sol::protected_function& function, std::string_view callback_name)
        {
            if (!function.valid()) {
                m_last_error.clear();
                return true;
            }
            if (!RunProtected([&]() { return function(); })) {
                m_last_error = "Lua application callback '" +
                    std::string{callback_name} + "': " + m_last_error;
                return false;
            }
            m_last_error.clear();
            return true;
        }

        bool InvokeApplicationCallback(
            sol::protected_function& function, std::string_view callback_name,
            float delta_seconds)
        {
            if (!function.valid()) {
                m_last_error.clear();
                return true;
            }
            if (!RunProtected([&]() { return function(delta_seconds); })) {
                m_last_error = "Lua application callback '" +
                    std::string{callback_name} + "': " + m_last_error;
                return false;
            }
            m_last_error.clear();
            return true;
        }

        bool IsApplicationStarted()
        {
            if (!m_initialized) {
                m_last_error = "Scripting engine is not initialized.";
                return false;
            }
            if (!m_application_started) {
                m_last_error = "Lua application is not started.";
                return false;
            }
            return true;
        }

        void ResetApplicationCallbacks()
        {
            m_application_init = sol::protected_function{};
            m_application_update = sol::protected_function{};
            m_application_draw = sol::protected_function{};
            m_application_quit = sol::protected_function{};
            m_application_loaded = false;
            m_application_started = false;
        }

        sol::protected_function_result CallProtected(
            sol::protected_function& function, ECS::Entity entity)
        {
            auto* lua_state = m_lua.lua_state();
            m_heap_allocator.ClearQuotaExceeded();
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
            std::string message = error.what();
            if (m_heap_allocator.WasQuotaExceeded()) {
                message = QuotaExceededMessage(message);
            }
            return message;
        }

        std::string QuotaExceededMessage(std::string_view detail) const
        {
            const auto quota_megabytes = LuaHeapQuotaBytes / (1024u * 1024u);
            return "Lua heap quota exceeded (" +
                std::to_string(quota_megabytes) + " MiB); " +
                std::string{detail};
        }

        std::string ContextualError(
            std::string_view asset_id, ECS::Entity entity,
            std::string_view callback, std::string_view message) const
        {
            return "Lua script '" + std::string{asset_id} + "', entity " +
                std::to_string(entity.index) + ":" +
                std::to_string(entity.generation) + ", callback " +
                std::string{callback} + ": " + std::string{message};
        }

        std::string ContextualError(
            const RuntimeInstance& instance, std::string_view callback,
            std::string_view message) const
        {
            return ContextualError(
                instance.asset_id, instance.entity, callback, message);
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
            if (name == "stratium.core") {
                return {
                    sol::make_object(m_lua, CreateCoreModule()), {}};
            }
            if (name == "stratium.ecs") {
                return {
                    sol::make_object(m_lua, CreateECSModule()), {}};
            }
            if (name == "stratium.input") {
                return {
                    sol::make_object(m_lua, CreateInputModule()), {}};
            }
            if (name == "stratium.audio") {
                return {
                    sol::make_object(m_lua, CreateAudioModule()), {}};
            }
            if (name == "stratium.physics") {
                return {
                    sol::make_object(m_lua, CreatePhysicsModule()), {}};
            }
            if (name == "stratium.assets") {
                return {
                    sol::make_object(m_lua, CreateAssetsModule()), {}};
            }
            if (name == "stratium.graphics") {
                return {
                    sol::make_object(m_lua, CreateGraphicsModule()), {}};
            }
            if (name == "stratium.scene") {
                return {
                    sol::make_object(m_lua, CreateSceneModule()), {}};
            }
            if (name == "stratium.runtime") {
                return {
                    sol::make_object(m_lua, CreateRuntimeModule()), {}};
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

        sol::table CreateSceneModule()
        {
            auto module = m_lua.create_table();
            module.set_function(
                "set_mode", [this](const std::string& mode) {
                    if (mode != "2d" && mode != "3d") {
                        return std::tuple{
                            false,
                            std::string{"Scene mode must be '2d' or '3d'."}};
                    }
                    if (m_world->GetRegistry().IsIterating() ||
                        !m_world->GetRegistry().GetAliveEntities().empty()) {
                        return std::tuple{
                            false,
                            std::string{
                                "Scene mode can only change before entities are created."}};
                    }
                    m_world->set_scene_type(mode == "3d"
                        ? World::scene_type::three_dimensional
                        : World::scene_type::two_dimensional);
                    return std::tuple{true, std::string{}};
                });
            module.set_function("is_2d", [this] {
                return m_world->get_scene_type() ==
                       World::scene_type::two_dimensional;
            });
            module.set_function("is_3d", [this] {
                return m_world->get_scene_type() ==
                       World::scene_type::three_dimensional;
            });
            module.set_function(
                "add_camera",
                [this](ECS::Entity entity, bool primary) {
                    if (!m_world->IsAlive(entity) ||
                        m_world->GetRegistry().Has<Graphics::camera_component>(
                            entity)) {
                        return false;
                    }
                    m_world->GetRegistry().Emplace<Graphics::camera_component>(
                        entity, Graphics::camera_component{.primary = primary});
                    return true;
                });
            module.set_function(
                "get_camera", [this](ECS::Entity entity) -> sol::object {
                    const auto* camera =
                        m_world->GetRegistry().TryGet<Graphics::camera_component>(
                            entity);
                    if (!camera) {
                        return sol::make_object(m_lua, sol::nil);
                    }
                    auto result = m_lua.create_table();
                    result["primary"] = camera->primary;
                    result["orthographic_height"] =
                        camera->orthographic_height;
                    result["vertical_fov_radians"] =
                        camera->vertical_fov_radians;
                    result["near_plane"] = camera->near_plane;
                    result["far_plane"] = camera->far_plane;
                    return result;
                });
            module.set_function(
                "set_camera",
                [this](
                    ECS::Entity entity, bool primary,
                    float orthographic_height, float vertical_fov_radians,
                    float near_plane, float far_plane) {
                    auto* camera =
                        m_world->GetRegistry().TryGet<Graphics::camera_component>(
                            entity);
                    if (!camera || !std::isfinite(orthographic_height) ||
                        orthographic_height <= 0.0f ||
                        !std::isfinite(vertical_fov_radians) ||
                        vertical_fov_radians <= 0.0f ||
                        vertical_fov_radians >=
                            3.14159265358979323846f ||
                        !std::isfinite(near_plane) ||
                        !std::isfinite(far_plane) ||
                        near_plane <= 0.0f || far_plane <= near_plane) {
                        return false;
                    }
                    camera->primary = primary;
                    camera->orthographic_height = orthographic_height;
                    camera->vertical_fov_radians = vertical_fov_radians;
                    camera->near_plane = near_plane;
                    camera->far_plane = far_plane;
                    return true;
                });
            module.set_function(
                "remove_camera", [this](ECS::Entity entity) {
                    return m_world->GetRegistry()
                        .Remove<Graphics::camera_component>(entity);
                });
            module.set_function(
                "add_light",
                [this](
                    ECS::Entity entity, const std::string& type,
                    const glm::vec3& color, float intensity) {
                    if (!m_world->IsAlive(entity) ||
                        m_world->GetRegistry().Has<Graphics::light_component>(
                            entity) ||
                        (type != "directional" && type != "point") ||
                        !IsFinite(color) || !std::isfinite(intensity) ||
                        color.x < 0.0f || color.y < 0.0f ||
                        color.z < 0.0f || intensity < 0.0f) {
                        return false;
                    }
                    Graphics::light_component light;
                    light.type = type == "point"
                        ? Graphics::light_type::point
                        : Graphics::light_type::directional;
                    light.color = color;
                    light.intensity = intensity;
                    m_world->GetRegistry().Emplace<Graphics::light_component>(
                        entity, light);
                    return true;
                });
            module.set_function(
                "get_light", [this](ECS::Entity entity) -> sol::object {
                    const auto* light =
                        m_world->GetRegistry().TryGet<Graphics::light_component>(
                            entity);
                    if (!light) {
                        return sol::make_object(m_lua, sol::nil);
                    }
                    auto result = m_lua.create_table();
                    result["type"] =
                        light->type == Graphics::light_type::point
                            ? "point"
                            : "directional";
                    result["color"] = light->color;
                    result["intensity"] = light->intensity;
                    result["enabled"] = light->enabled;
                    return result;
                });
            module.set_function(
                "set_light",
                [this](
                    ECS::Entity entity, const std::string& type,
                    const glm::vec3& color, float intensity, bool enabled) {
                    auto* light =
                        m_world->GetRegistry().TryGet<Graphics::light_component>(
                            entity);
                    if (!light || (type != "directional" && type != "point") ||
                        !IsFinite(color) || !std::isfinite(intensity) ||
                        color.x < 0.0f || color.y < 0.0f ||
                        color.z < 0.0f || intensity < 0.0f) {
                        return false;
                    }
                    light->type = type == "point"
                        ? Graphics::light_type::point
                        : Graphics::light_type::directional;
                    light->color = color;
                    light->intensity = intensity;
                    light->enabled = enabled;
                    return true;
                });
            module.set_function(
                "remove_light", [this](ECS::Entity entity) {
                    return m_world->GetRegistry()
                        .Remove<Graphics::light_component>(entity);
                });
            return module;
        }

        sol::table CreateCoreModule()
        {
            auto module = m_lua.create_table();
            module.set_function("is_playing", [this] {
                return m_scripts_running;
            });
            module.set_function("entity_count", [this] {
                return m_world->EntityCount();
            });
            return module;
        }

        sol::table CreateECSModule()
        {
            auto module = m_lua.create_table();
            module.set_function("entity_count", [this] {
                return m_world->EntityCount();
            });
            module.set_function("get_name", [this](ECS::Entity entity) {
                if (!m_world->IsAlive(entity)) {
                    return sol::make_object(m_lua, sol::nil);
                }
                return sol::make_object(
                    m_lua, std::string{m_world->GetEntityName(entity)});
            });
            module.set_function(
                "set_name", [this](ECS::Entity entity, const std::string& name) {
                    return m_world->SetEntityName(entity, name);
                });
            module.set_function(
                "find_by_name", [this](const std::string& name) -> sol::object {
                    sol::object found = sol::make_object(m_lua, sol::nil);
                    for (const auto entity :
                         m_world->GetRegistry().GetAliveEntities()) {
                        if (m_world->GetEntityName(entity) == name) {
                            found = sol::make_object(m_lua, entity);
                            break;
                        }
                    }
                    return found;
                });
            module.set_function(
                "has_transform", [this](ECS::Entity entity) {
                    return m_world->IsAlive(entity) &&
                           m_world->TryGetTransform(entity) != nullptr;
                });
            module.set_function(
                "get_parent", [this](ECS::Entity entity) -> sol::object {
                    if (!m_world->IsAlive(entity)) {
                        return sol::make_object(m_lua, sol::nil);
                    }
                    const auto* transform = m_world->TryGetTransform(entity);
                    return transform && transform->GetParent()
                        ? sol::make_object(m_lua, transform->GetParent())
                        : sol::make_object(m_lua, sol::nil);
                });
            module.set_function(
                "set_parent", [this](ECS::Entity child, ECS::Entity parent) {
                    return m_world->SetParent(child, parent);
                });
            module.set_function(
                "clear_parent", [this](ECS::Entity child) {
                    return m_world->SetParent(child, {});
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
            module.set_function(
                "translate",
                [this](ECS::Entity entity, const glm::vec3& offset) {
                    if (!m_world->IsAlive(entity) || !IsFinite(offset)) {
                        return false;
                    }
                    auto* transform = m_world->TryGetTransform(entity);
                    if (!transform) {
                        transform = &m_world->AddTransform(entity);
                    }
                    transform->SetLocalPosition(
                        transform->GetLocalPosition() + offset);
                    return true;
                });
            module.set_function(
                "get_scale", [this](ECS::Entity entity) -> sol::object {
                    const auto* transform = m_world->TryGetTransform(entity);
                    return transform
                        ? sol::make_object(m_lua, transform->GetLocalScale())
                        : sol::make_object(m_lua, sol::nil);
                });
            module.set_function(
                "set_scale",
                [this](ECS::Entity entity, const glm::vec3& scale) {
                    if (!m_world->IsAlive(entity) || !IsFinite(scale) ||
                        scale.x == 0.0f || scale.y == 0.0f || scale.z == 0.0f) {
                        return false;
                    }
                    auto* transform = m_world->TryGetTransform(entity);
                    if (!transform) {
                        transform = &m_world->AddTransform(entity);
                    }
                    transform->SetLocalScale(scale);
                    return true;
                });
            module.set_function(
                "get_rotation", [this](ECS::Entity entity) -> sol::object {
                    const auto* transform = m_world->TryGetTransform(entity);
                    return transform
                        ? sol::make_object(m_lua, transform->GetLocalRotation())
                        : sol::make_object(m_lua, sol::nil);
                });
            module.set_function(
                "set_rotation",
                [this](ECS::Entity entity, const glm::quat& rotation) {
                    if (!m_world->IsAlive(entity) ||
                        !std::isfinite(rotation.w) ||
                        !std::isfinite(rotation.x) ||
                        !std::isfinite(rotation.y) ||
                        !std::isfinite(rotation.z)) {
                        return false;
                    }
                    const float length_squared =
                        rotation.w * rotation.w + rotation.x * rotation.x +
                        rotation.y * rotation.y + rotation.z * rotation.z;
                    if (!std::isfinite(length_squared) ||
                        length_squared <= std::numeric_limits<float>::epsilon()) {
                        return false;
                    }
                    auto* transform = m_world->TryGetTransform(entity);
                    if (!transform) {
                        transform = &m_world->AddTransform(entity);
                    }
                    transform->SetLocalRotation(glm::normalize(rotation));
                    return true;
                });
            module.set_function(
                "rotate",
                [this](ECS::Entity entity, const glm::quat& rotation) {
                    if (!m_world->IsAlive(entity) ||
                        !std::isfinite(rotation.w) ||
                        !std::isfinite(rotation.x) ||
                        !std::isfinite(rotation.y) ||
                        !std::isfinite(rotation.z)) {
                        return false;
                    }
                    const float length_squared =
                        rotation.w * rotation.w + rotation.x * rotation.x +
                        rotation.y * rotation.y + rotation.z * rotation.z;
                    if (!std::isfinite(length_squared) ||
                        length_squared <= std::numeric_limits<float>::epsilon()) {
                        return false;
                    }
                    auto* transform = m_world->TryGetTransform(entity);
                    if (!transform) {
                        transform = &m_world->AddTransform(entity);
                    }
                    const auto result =
                        transform->GetLocalRotation() * glm::normalize(rotation);
                    transform->SetLocalRotation(glm::normalize(result));
                    return true;
                });
            return module;
        }

        sol::table CreateMathModule()
        {
            auto module = m_lua.create_table();
            module.set_function("vec2", [](float x, float y) {
                return glm::vec2{x, y};
            });
            module.set_function(
                "vec3", [](float x, float y, float z) {
                    return glm::vec3{x, y, z};
                });
            module.set_function(
                "quat", [](float w, float x, float y, float z) {
                    const float length_squared =
                        w * w + x * x + y * y + z * z;
                    if (!std::isfinite(length_squared) ||
                        length_squared <=
                            std::numeric_limits<float>::epsilon()) {
                        throw sol::error(
                            "Quaternion values must be finite and non-zero.");
                    }
                    return glm::normalize(glm::quat{w, x, y, z});
                });
            module.set_function("vec4", [](float x, float y, float z, float w) {
                return glm::vec4{x, y, z, w};
            });
            module.set_function(
                "dot", [](const glm::vec3& left, const glm::vec3& right) {
                    return glm::dot(left, right);
                });
            module.set_function(
                "cross", [](const glm::vec3& left, const glm::vec3& right) {
                    return glm::cross(left, right);
                });
            module.set_function("length", [](const glm::vec3& value) {
                return glm::length(value);
            });
            module.set_function(
                "normalize", [](const glm::vec3& value) {
                    const float length = glm::length(value);
                    if (!IsFinite(value) || !std::isfinite(length) ||
                        length <= std::numeric_limits<float>::epsilon()) {
                        throw sol::error(
                            "Cannot normalize a non-finite or zero vector.");
                    }
                    return value / length;
                });
            module.set_function(
                "distance", [](const glm::vec3& left, const glm::vec3& right) {
                    return glm::distance(left, right);
                });
            module.set_function(
                "lerp",
                [](const glm::vec3& start, const glm::vec3& end, float amount) {
                    if (!IsFinite(start) || !IsFinite(end) ||
                        !std::isfinite(amount)) {
                        throw sol::error("Lerp arguments must be finite.");
                    }
                    return glm::mix(start, end, amount);
                });
            return module;
        }

        sol::table CreateRuntimeModule()
        {
            auto module = m_lua.create_table();
            module.set_function("quit", [this] {
                if (!m_services.request_quit) {
                    return std::tuple{
                        false,
                        std::string{"Runtime quit service is unavailable."}};
                }
                m_services.request_quit();
                return std::tuple{true, std::string{}};
            });
            return module;
        }

        sol::table CreateInputModule()
        {
            auto module = m_lua.create_table();
            module.set_function("is_available", [this] {
                return m_services.input != nullptr;
            });
            module.set_function(
                "is_key_down", [this](const std::string& name) {
                    const auto key = SDL_GetScancodeFromName(name.c_str());
                    if (key == SDL_SCANCODE_UNKNOWN) {
                        throw sol::error("Unknown SDL scancode name: " + name);
                    }
                    return m_services.input &&
                           m_services.input->IsKeyDown(key);
                });
            module.set_function(
                "was_key_pressed", [this](const std::string& name) {
                    const auto key = SDL_GetScancodeFromName(name.c_str());
                    if (key == SDL_SCANCODE_UNKNOWN) {
                        throw sol::error("Unknown SDL scancode name: " + name);
                    }
                    return m_services.input &&
                           m_services.input->WasKeyPressed(key);
                });
            module.set_function(
                "was_key_released", [this](const std::string& name) {
                    const auto key = SDL_GetScancodeFromName(name.c_str());
                    if (key == SDL_SCANCODE_UNKNOWN) {
                        throw sol::error("Unknown SDL scancode name: " + name);
                    }
                    return m_services.input &&
                           m_services.input->WasKeyReleased(key);
                });
            module.set_function(
                "is_mouse_button_down",
                [this](const std::string& name) {
                    const auto button = ParseMouseButton(name);
                    return m_services.input &&
                           m_services.input->IsMouseButtonDown(button);
                });
            module.set_function(
                "was_mouse_button_pressed",
                [this](const std::string& name) {
                    const auto button = ParseMouseButton(name);
                    return m_services.input &&
                           m_services.input->WasMouseButtonPressed(button);
                });
            module.set_function(
                "was_mouse_button_released",
                [this](const std::string& name) {
                    const auto button = ParseMouseButton(name);
                    return m_services.input &&
                           m_services.input->WasMouseButtonReleased(button);
                });
            module.set_function("mouse_position", [this] {
                return m_services.input
                    ? glm::vec2{
                          m_services.input->GetMouseX(),
                          m_services.input->GetMouseY()}
                    : glm::vec2{0.0f};
            });
            module.set_function("mouse_delta", [this] {
                return m_services.input
                    ? glm::vec2{
                          m_services.input->GetMouseDeltaX(),
                          m_services.input->GetMouseDeltaY()}
                    : glm::vec2{0.0f};
            });
            module.set_function("mouse_wheel", [this] {
                return m_services.input
                    ? glm::vec2{
                          m_services.input->GetMouseWheelX(),
                          m_services.input->GetMouseWheelY()}
                    : glm::vec2{0.0f};
            });
            module.set_function("text_input", [this] {
                return m_services.input
                    ? m_services.input->GetTextInput()
                    : std::string{};
            });
            module.set_function("modifiers", [this] {
                auto modifiers = m_lua.create_table();
                const auto mask = m_services.input
                    ? m_services.input->GetKeyModifiers()
                    : SDL_KMOD_NONE;
                modifiers["shift"] = (mask & SDL_KMOD_SHIFT) != 0;
                modifiers["ctrl"] = (mask & SDL_KMOD_CTRL) != 0;
                modifiers["alt"] = (mask & SDL_KMOD_ALT) != 0;
                modifiers["gui"] = (mask & SDL_KMOD_GUI) != 0;
                return modifiers;
            });
            return module;
        }

        sol::table CreateAudioModule()
        {
            auto module = m_lua.create_table();
            module.set_function(
                "play", [this](const std::string& asset_id) {
                    std::string error;
                    const auto handle = LoadAudioSound(asset_id, error);
                    if (!handle) {
                        return std::tuple{false, std::move(error)};
                    }
                    if (!m_services.audio->Play(handle)) {
                        return std::tuple{
                            false, m_services.audio->GetLastError()};
                    }
                    return std::tuple{true, std::string{}};
                });
            module.set_function(
                "stop", [this](const std::string& asset_id) {
                    const auto found = m_audio_sounds.find(asset_id);
                    if (!m_services.audio || found == m_audio_sounds.end()) {
                        return std::tuple{
                            false, std::string{"Sound is not loaded by Lua."}};
                    }
                    const bool stopped = m_services.audio->Stop(found->second);
                    return std::tuple{
                        stopped,
                        stopped ? std::string{}
                                : m_services.audio->GetLastError()};
                });
            module.set_function(
                "is_playing", [this](const std::string& asset_id) {
                    const auto found = m_audio_sounds.find(asset_id);
                    return m_services.audio && found != m_audio_sounds.end() &&
                           m_services.audio->IsPlaying(found->second);
                });
            module.set_function(
                "set_volume",
                [this](const std::string& asset_id, float volume) {
                    const auto found = m_audio_sounds.find(asset_id);
                    if (!m_services.audio || found == m_audio_sounds.end()) {
                        return std::tuple{
                            false, std::string{"Sound is not loaded by Lua."}};
                    }
                    if (!std::isfinite(volume) || volume < 0.0f ||
                        volume > 1.0f) {
                        return std::tuple{
                            false, std::string{
                                       "Sound volume must be between 0 and 1."}};
                    }
                    const bool changed =
                        m_services.audio->SetVolume(found->second, volume);
                    return std::tuple{
                        changed,
                        changed ? std::string{}
                                : m_services.audio->GetLastError()};
                });
            module.set_function(
                "set_master_volume", [this](float volume) {
                    if (!m_services.audio) {
                        return std::tuple{
                            false, std::string{"Audio module is unavailable."}};
                    }
                    if (!std::isfinite(volume) || volume < 0.0f ||
                        volume > 1.0f) {
                        return std::tuple{
                            false, std::string{
                                       "Master volume must be between 0 and 1."}};
                    }
                    const bool changed =
                        m_services.audio->SetMasterVolume(volume);
                    return std::tuple{
                        changed,
                        changed ? std::string{}
                                : m_services.audio->GetLastError()};
                });
            return module;
        }

        sol::table CreatePhysicsModule()
        {
            auto module = m_lua.create_table();
            module.set_function(
                "set_linear_velocity_2d",
                [this](ECS::Entity entity, const glm::vec2& velocity) {
                    if (!m_services.physics_2d || !m_world->IsAlive(entity) ||
                        !std::isfinite(velocity.x) ||
                        !std::isfinite(velocity.y)) {
                        return false;
                    }
                    const auto* body =
                        m_world->GetRegistry().TryGet<RigidBody2D>(entity);
                    return body && body->GetHandle() &&
                           m_services.physics_2d->SetLinearVelocity(
                               body->GetHandle(), velocity);
                });
            module.set_function(
                "set_linear_velocity_3d",
                [this](ECS::Entity entity, const glm::vec3& velocity) {
                    if (!m_services.physics || !m_world->IsAlive(entity) ||
                        !IsFinite(velocity)) {
                        return false;
                    }
                    const auto* body =
                        m_world->GetRegistry().TryGet<RigidBody>(entity);
                    return body && body->GetHandle() &&
                           m_services.physics->SetLinearVelocity(
                               body->GetHandle(), velocity);
                });
            module.set_function(
                "apply_impulse_2d",
                [this](ECS::Entity entity, const glm::vec2& impulse) {
                    if (!m_services.physics_2d || !m_world->IsAlive(entity) ||
                        !std::isfinite(impulse.x) ||
                        !std::isfinite(impulse.y)) {
                        return false;
                    }
                    const auto* body =
                        m_world->GetRegistry().TryGet<RigidBody2D>(entity);
                    return body && body->GetHandle() &&
                           m_services.physics_2d->ApplyLinearImpulse(
                               body->GetHandle(), impulse);
                });
            module.set_function(
                "apply_impulse_3d",
                [this](ECS::Entity entity, const glm::vec3& impulse) {
                    if (!m_services.physics || !m_world->IsAlive(entity) ||
                        !IsFinite(impulse)) {
                        return false;
                    }
                    const auto* body =
                        m_world->GetRegistry().TryGet<RigidBody>(entity);
                    return body && body->GetHandle() &&
                           m_services.physics->AddImpulse(
                               body->GetHandle(), impulse);
                });
            module.set_function(
                "get_body_state", [this](ECS::Entity entity) -> sol::object {
                    if (!m_world->IsAlive(entity)) {
                        return sol::make_object(m_lua, sol::nil);
                    }
                    if (m_services.physics) {
                        const auto* body =
                            m_world->GetRegistry().TryGet<RigidBody>(entity);
                        if (body && body->GetHandle()) {
                            const auto state = m_services.physics->GetBodyState(
                                body->GetHandle());
                            if (state) {
                                auto result = m_lua.create_table();
                                result["dimension"] = "3d";
                                result["position"] = state->position;
                                result["rotation"] = state->rotation;
                                result["velocity"] = state->linear_velocity;
                                result["active"] = state->is_active;
                                return sol::make_object(m_lua, result);
                            }
                        }
                    }
                    if (m_services.physics_2d) {
                        const auto* body =
                            m_world->GetRegistry().TryGet<RigidBody2D>(entity);
                        if (body && body->GetHandle()) {
                            const auto state =
                                m_services.physics_2d->GetBodyState(
                                    body->GetHandle());
                            if (state) {
                                auto result = m_lua.create_table();
                                result["dimension"] = "2d";
                                result["position"] = state->position;
                                result["angle"] = state->angle;
                                result["velocity"] = state->linear_velocity;
                                result["angular_velocity"] =
                                    state->angular_velocity;
                                result["active"] = state->is_active;
                                return sol::make_object(m_lua, result);
                            }
                        }
                    }
                    return sol::make_object(m_lua, sol::nil);
                });
            module.set_function(
                "raycast_3d",
                [this](
                    const glm::vec3& origin, const glm::vec3& direction,
                    float max_distance)
                    -> std::tuple<sol::object, std::string> {
                    if (!m_services.physics) {
                        return {
                            sol::make_object(m_lua, sol::nil),
                            "3D Physics is unavailable."};
                    }
                    const auto hit = m_services.physics->RayCast(
                        origin, direction, max_distance);
                    if (!hit) {
                        return {
                            sol::make_object(m_lua, sol::nil),
                            m_services.physics->GetLastError()};
                    }
                    const auto entity = FindEntity(hit->body);
                    if (!entity) {
                        return {
                            sol::make_object(m_lua, sol::nil),
                            "Ray hit a body that is not attached to an entity."};
                    }
                    auto result = m_lua.create_table();
                    result["entity"] = entity;
                    result["position"] = hit->position;
                    result["distance"] = hit->distance;
                    return {sol::make_object(m_lua, result), {}};
                });
            module.set_function(
                "raycast_2d",
                [this](
                    const glm::vec2& origin, const glm::vec2& direction,
                    float max_distance)
                    -> std::tuple<sol::object, std::string> {
                    if (!m_services.physics_2d) {
                        return {
                            sol::make_object(m_lua, sol::nil),
                            "2D Physics is unavailable."};
                    }
                    const auto hit = m_services.physics_2d->RayCast(
                        origin, direction, max_distance);
                    if (!hit) {
                        return {
                            sol::make_object(m_lua, sol::nil),
                            m_services.physics_2d->GetLastError()};
                    }
                    const auto entity = FindEntity(hit->body);
                    if (!entity) {
                        return {
                            sol::make_object(m_lua, sol::nil),
                            "Ray hit a body that is not attached to an entity."};
                    }
                    auto result = m_lua.create_table();
                    result["entity"] = entity;
                    result["position"] = hit->position;
                    result["normal"] = hit->normal;
                    result["distance"] = hit->distance;
                    return {sol::make_object(m_lua, result), {}};
                });
            return module;
        }

        sol::table CreateAssetsModule()
        {
            auto module = m_lua.create_table();
            module.set_function(
                "read_text",
                [this](const std::string& asset_id)
                    -> std::tuple<sol::object, std::string> {
                    std::filesystem::path path;
                    std::string relative_path;
                    std::string error;
                    if (!ResolveProjectAsset(
                            asset_id, {".json", ".toml", ".txt", ".csv"},
                            MaximumScriptReadableAssetBytes, path,
                            relative_path, error)) {
                        return {sol::make_object(m_lua, sol::nil), error};
                    }
                    if (!m_services.assets ||
                        !m_services.assets->IsInitialized()) {
                        return {
                            sol::make_object(m_lua, sol::nil),
                            "AssetManager is unavailable."};
                    }
                    const auto handle = m_services.assets->Load(relative_path);
                    if (!handle) {
                        return {
                            sol::make_object(m_lua, sol::nil),
                            m_services.assets->GetLastError()};
                    }
                    const auto* asset = m_services.assets->Get(handle);
                    if (!asset) {
                        m_services.assets->Unload(handle);
                        return {
                            sol::make_object(m_lua, sol::nil),
                            "AssetManager returned an invalid asset handle."};
                    }
                    std::string contents = asset->content;
                    if (!m_services.assets->Unload(handle)) {
                        return {
                            sol::make_object(m_lua, sol::nil),
                            m_services.assets->GetLastError()};
                    }
                    return {
                        sol::make_object(m_lua, std::move(contents)), {}};
                });
            module.set_function(
                "load_model",
                [this](const std::string& asset_id)
                    -> std::tuple<sol::object, std::string> {
                    if (!m_services.assets ||
                        !m_services.assets->IsInitialized()) {
                        return {
                            sol::make_object(m_lua, sol::nil),
                            "AssetManager is unavailable."};
                    }
                    std::filesystem::path absolute_path;
                    std::string relative_path;
                    std::string error;
                    if (!ResolveProjectAsset(
                            asset_id, {".gltf", ".glb"},
                            MaximumScriptModelAssetBytes, absolute_path,
                            relative_path, error)) {
                        return {
                            sol::make_object(m_lua, sol::nil),
                            std::move(error)};
                    }
                    Assets::ModelAsset asset;
                    if (!Assets::ImportGltfModel(
                            *m_services.assets, relative_path, asset, error)) {
                        return {
                            sol::make_object(m_lua, sol::nil),
                            std::move(error)};
                    }
                    if (m_next_model_resource_id == 0) {
                        return {
                            sol::make_object(m_lua, sol::nil),
                            "Model resource handle capacity is exhausted."};
                    }

                    const auto resource_id = m_next_model_resource_id++;
                    ModelResource resource;
                    resource.source_asset_id = asset_id;
                    resource.asset = std::move(asset);
                    resource.textures.resize(resource.asset.textures.size());
                    const auto [resource_iterator, inserted] =
                        m_model_resources.emplace(resource_id, std::move(resource));
                    if (!inserted) {
                        return {
                            sol::make_object(m_lua, sol::nil),
                            "Could not allocate a unique model resource handle."};
                    }

                    auto result = m_lua.create_table();
                    result["handle"] = resource_id;
                    result["source"] = asset_id;
                    result["primitive_count"] =
                        resource_iterator->second.asset.primitives.size();
                    result["texture_count"] =
                        resource_iterator->second.asset.textures.size();
                    auto animations = m_lua.create_table();
                    for (std::size_t index = 0;
                         index < resource_iterator->second.asset.animations.size();
                         ++index) {
                        const auto& animation =
                            resource_iterator->second.asset.animations[index];
                        auto animation_info = m_lua.create_table();
                        animation_info["index"] = index + 1;
                        animation_info["name"] = animation.name;
                        animation_info["channel_count"] = animation.channels.size();
                        animations[index + 1] = animation_info;
                    }
                    result["animations"] = animations;
                    return {sol::make_object(m_lua, result), {}};
                });
            return module;
        }

        sol::table CreateGraphicsModule()
        {
            auto module = m_lua.create_table();
            module.set_function("is_available", [this] {
                return m_services.graphics &&
                       m_services.graphics->IsInitialized();
            });
            module.set_function(
                "create_quad",
                [this](
                    ECS::Entity entity, const glm::vec4& tint,
                    std::int32_t layer) {
                    if (!IsValidTint(tint) || !m_world->IsAlive(entity)) {
                        return std::tuple{
                            false,
                            std::string{"Entity and tint must be valid."}};
                    }
                    if (m_world->get_scene_type() !=
                        World::scene_type::two_dimensional) {
                        return std::tuple{
                            false,
                            std::string{"Quads can only be created in 2D scenes."}};
                    }
                    Graphics::MeshHandle quad;
                    std::string error;
                    if (!EnsureScriptQuad(quad, error)) {
                        return std::tuple{false, std::move(error)};
                    }
                    auto& registry = m_world->GetRegistry();
                    if (registry.Has<Graphics::MeshRender>(entity)) {
                        return std::tuple{
                            false,
                            std::string{
                                "Entity already has a 3D render component."}};
                    }
                    auto* renderable =
                        registry.TryGet<Graphics::MeshRender2D>(entity);
                    if (!renderable) {
                        renderable =
                            &registry.Emplace<Graphics::MeshRender2D>(entity);
                    }
                    if (!m_world->TryGetTransform(entity)) {
                        m_world->AddTransform(entity);
                    }
                    renderable->mesh = quad;
                    renderable->layer = layer;
                    renderable->visible = true;
                    renderable->asset_id = "stratium://primitives/quad-2d";
                    renderable->texture = {};
                    renderable->texture_asset_id.clear();
                    renderable->tint = tint;
                    return std::tuple{true, std::string{}};
                });
            module.set_function(
                "create_sprite",
                [this](
                    ECS::Entity entity, const std::string& asset_id,
                    std::int32_t layer) {
                    if (!m_world->IsAlive(entity)) {
                        return std::tuple{
                            false, std::string{"Entity is not alive."}};
                    }
                    if (!m_services.assets ||
                        !m_services.assets->IsInitialized()) {
                        return std::tuple{
                            false, std::string{"AssetManager is unavailable."}};
                    }
                    if (!m_services.graphics ||
                        !m_services.graphics->IsInitialized()) {
                        return std::tuple{
                            false, std::string{"Renderer is unavailable."}};
                    }
                    if (m_world->get_scene_type() !=
                        World::scene_type::two_dimensional) {
                        return std::tuple{
                            false,
                            std::string{
                                "Sprites can only be created in 2D scenes."}};
                    }
                    std::filesystem::path absolute_path;
                    std::string relative_path;
                    std::string error;
                    if (!ResolveProjectAsset(
                            asset_id, {".png", ".jpg", ".jpeg", ".ktx2"},
                            MaximumScriptAudioAssetBytes, absolute_path,
                            relative_path, error)) {
                        return std::tuple{false, std::move(error)};
                    }
                    auto& registry = m_world->GetRegistry();
                    if (registry.Has<Graphics::MeshRender>(entity)) {
                        return std::tuple{
                            false,
                            std::string{
                                "Entity already has a 3D render component."}};
                    }
                    Graphics::TextureHandle texture;
                    if (const auto found =
                            m_script_textures.find(relative_path);
                        found != m_script_textures.end() &&
                        m_services.graphics->IsTextureValid(found->second)) {
                        texture = found->second;
                    } else {
                        const auto asset = m_services.assets->Load(relative_path);
                        if (!asset) {
                            return std::tuple{
                                false, m_services.assets->GetLastError()};
                        }
                        const auto* data = m_services.assets->Get(asset);
                        if (!data) {
                            const bool unloaded =
                                m_services.assets->Unload(asset);
                            return std::tuple{
                                false,
                                std::string{
                                    "AssetManager returned an invalid image."} +
                                    (unloaded
                                         ? std::string{}
                                         : " Cleanup failed: " +
                                               m_services.assets->GetLastError())};
                        }
                        auto extension =
                            std::filesystem::path{relative_path}.extension().string();
                        std::transform(
                            extension.begin(), extension.end(), extension.begin(),
                            [](unsigned char character) {
                                return static_cast<char>(std::tolower(character));
                            });
                        texture = extension == ".jpg" || extension == ".jpeg"
                            ? m_services.graphics->CreateTextureFromJPEG(
                                  data->GetBytes())
                            : extension == ".ktx2"
                                ? m_services.graphics->CreateTextureFromKTX2(
                                      data->GetBytes())
                                : m_services.graphics->CreateTextureFromPNG(
                                      data->GetBytes());
                        const auto renderer_error =
                            m_services.graphics->GetLastError();
                        if (!m_services.assets->Unload(asset)) {
                            if (texture &&
                                !m_services.graphics->DestroyTexture(texture)) {
                                error = "; GPU cleanup failed: " +
                                        m_services.graphics->GetLastError();
                            }
                            return std::tuple{
                                false,
                                "Could not release sprite asset: " +
                                    m_services.assets->GetLastError() + error};
                        }
                        if (!m_services.graphics->IsTextureValid(texture)) {
                            return std::tuple{
                                false,
                                "Could not create sprite texture: " +
                                    renderer_error};
                        }
                        m_script_textures.insert_or_assign(
                            relative_path, texture);
                    }
                    Graphics::MeshHandle quad;
                    if (!EnsureScriptQuad(quad, error)) {
                        return std::tuple{false, std::move(error)};
                    }
                    auto* renderable =
                        registry.TryGet<Graphics::MeshRender2D>(entity);
                    if (!renderable) {
                        renderable =
                            &registry.Emplace<Graphics::MeshRender2D>(entity);
                    }
                    if (!m_world->TryGetTransform(entity)) {
                        m_world->AddTransform(entity);
                    }
                    renderable->mesh = quad;
                    renderable->layer = layer;
                    renderable->visible = true;
                    renderable->asset_id = "stratium://primitives/quad-2d";
                    renderable->texture = texture;
                    renderable->texture_asset_id = std::move(relative_path);
                    renderable->tint = glm::vec4{1.0f};
                    return std::tuple{true, std::string{}};
                });
            module.set_function(
                "is_visible", [this](ECS::Entity entity) -> sol::object {
                    if (!m_world->IsAlive(entity)) {
                        return sol::make_object(m_lua, sol::nil);
                    }
                    const auto* sprite =
                        m_world->GetRegistry().TryGet<Graphics::MeshRender2D>(
                            entity);
                    if (sprite) {
                        return sol::make_object(m_lua, sprite->visible);
                    }
                    const auto* mesh =
                        m_world->GetRegistry().TryGet<Graphics::MeshRender>(
                            entity);
                    return mesh
                        ? sol::make_object(m_lua, mesh->visible)
                        : sol::make_object(m_lua, sol::nil);
                });
            module.set_function(
                "set_visible", [this](ECS::Entity entity, bool visible) {
                    if (!m_world->IsAlive(entity)) {
                        return false;
                    }
                    auto& registry = m_world->GetRegistry();
                    if (auto* sprite =
                            registry.TryGet<Graphics::MeshRender2D>(entity)) {
                        sprite->visible = visible;
                        return true;
                    }
                    if (auto* mesh =
                            registry.TryGet<Graphics::MeshRender>(entity)) {
                        mesh->visible = visible;
                        return true;
                    }
                    return false;
                });
            module.set_function(
                "set_layer", [this](ECS::Entity entity, std::int32_t layer) {
                    if (!m_world->IsAlive(entity)) {
                        return false;
                    }
                    auto* sprite =
                        m_world->GetRegistry().TryGet<Graphics::MeshRender2D>(
                            entity);
                    if (!sprite) {
                        return false;
                    }
                    sprite->layer = layer;
                    return true;
                });
            module.set_function(
                "set_tint",
                [this](ECS::Entity entity, const glm::vec4& tint) {
                    if (!m_world->IsAlive(entity) || !IsFinite(tint) ||
                        glm::any(glm::lessThan(tint, glm::vec4{0.0f})) ||
                        glm::any(glm::greaterThan(tint, glm::vec4{1.0f}))) {
                        return false;
                    }
                    auto* sprite =
                        m_world->GetRegistry().TryGet<Graphics::MeshRender2D>(
                            entity);
                    if (!sprite) {
                        return false;
                    }
                    sprite->tint = tint;
                    return true;
                });
            module.set_function(
                "sprite_play", [this](ECS::Entity entity, bool loop) {
                    auto* sheet =
                        m_world->GetRegistry().TryGet<Graphics::SpriteSheet>(
                            entity);
                    if (!sheet) {
                        return false;
                    }
                    sheet->playing = true;
                    sheet->loop = loop;
                    return true;
                });
            module.set_function(
                "sprite_pause", [this](ECS::Entity entity) {
                    auto* sheet =
                        m_world->GetRegistry().TryGet<Graphics::SpriteSheet>(
                            entity);
                    if (!sheet) {
                        return false;
                    }
                    sheet->playing = false;
                    return true;
                });
            module.set_function(
                "sprite_set_frame",
                [this](ECS::Entity entity, std::uint32_t frame) {
                    auto* sheet =
                        m_world->GetRegistry().TryGet<Graphics::SpriteSheet>(
                            entity);
                    if (!sheet || sheet->frame_count == 0 ||
                        frame >= sheet->frame_count) {
                        return false;
                    }
                    sheet->current_frame = frame;
                    sheet->elapsed_seconds = 0.0f;
                    return true;
                });
            module.set_function(
                "sprite_state", [this](ECS::Entity entity) -> sol::object {
                    const auto* sheet =
                        m_world->GetRegistry().TryGet<Graphics::SpriteSheet>(
                            entity);
                    if (!sheet) {
                        return sol::make_object(m_lua, sol::nil);
                    }
                    auto result = m_lua.create_table();
                    result["frame"] = sheet->current_frame;
                    result["frame_count"] = sheet->frame_count;
                    result["fps"] = sheet->frames_per_second;
                    result["playing"] = sheet->playing;
                    result["loop"] = sheet->loop;
                    result["ping_pong"] = sheet->ping_pong;
                    return sol::make_object(m_lua, result);
                });
            module.set_function(
                "create_model",
                [this](ECS::Entity root, std::uint64_t resource_id) {
                    std::string error;
                    if (!CreateModelInstance(root, resource_id, error)) {
                        return std::tuple{false, std::move(error)};
                    }
                    return std::tuple{true, std::string{}};
                });
            module.set_function(
                "play_animation",
                [this](ECS::Entity root, std::uint32_t animation_number,
                       bool loop) {
                    const auto found =
                        m_model_instances.find(MakeEntityKey(root));
                    if (found == m_model_instances.end()) {
                        return std::tuple{
                            false, std::string{"Entity has no imported model."}};
                    }
                    const auto resource =
                        m_model_resources.find(found->second.resource_id);
                    if (resource == m_model_resources.end() ||
                        animation_number == 0 ||
                        animation_number > resource->second.asset.animations.size()) {
                        return std::tuple{
                            false, std::string{"Model animation index is invalid."}};
                    }
                    found->second.animation_index = animation_number - 1;
                    found->second.animation_time = 0.0f;
                    found->second.looping = loop;
                    found->second.playing = true;
                    found->second.reset_pose = false;
                    return std::tuple{true, std::string{}};
                });
            module.set_function(
                "pause_animation", [this](ECS::Entity root) {
                    const auto found =
                        m_model_instances.find(MakeEntityKey(root));
                    if (found == m_model_instances.end()) {
                        return false;
                    }
                    found->second.playing = false;
                    return true;
                });
            module.set_function(
                "stop_animation", [this](ECS::Entity root) {
                    const auto found =
                        m_model_instances.find(MakeEntityKey(root));
                    if (found == m_model_instances.end()) {
                        return false;
                    }
                    found->second.animation_index.reset();
                    found->second.animation_time = 0.0f;
                    found->second.playing = false;
                    found->second.reset_pose = true;
                    return true;
                });
            module.set_function(
                "animation_state", [this](ECS::Entity root) -> sol::object {
                    const auto found =
                        m_model_instances.find(MakeEntityKey(root));
                    if (found == m_model_instances.end()) {
                        return sol::make_object(m_lua, sol::nil);
                    }
                    auto result = m_lua.create_table();
                    result["playing"] = found->second.playing;
                    result["loop"] = found->second.looping;
                    result["time"] = found->second.animation_time;
                    if (found->second.animation_index) {
                        result["index"] =
                            *found->second.animation_index + 1;
                    }
                    return sol::make_object(m_lua, result);
                });
            return module;
        }

        bool BuildModelRenderVertices(
            const ModelResource& resource, std::uint32_t primitive_index,
            std::span<const float> morph_weights,
            std::span<const glm::mat4> joint_palette,
            std::vector<Graphics::Vertex3D>& vertices, std::string& error) const
        {
            vertices.clear();
            if (primitive_index >= resource.asset.primitives.size()) {
                error = "Model primitive index is outside the imported asset.";
                return false;
            }
            const auto& primitive = resource.asset.primitives[primitive_index];
            std::vector<Assets::ModelVertex> deformed_vertices;
            if (!Assets::DeformModelPrimitive(
                    primitive, morph_weights, joint_palette,
                    deformed_vertices, error)) {
                return false;
            }

            std::vector<std::uint32_t> triangle_indices;
            switch (primitive.mode) {
            case Assets::ModelPrimitiveMode::Triangles:
                if (primitive.indices.size() % 3 != 0) {
                    error = "Triangle primitive has an incomplete index triplet.";
                    return false;
                }
                triangle_indices = primitive.indices;
                break;
            case Assets::ModelPrimitiveMode::TriangleStrip:
                for (std::size_t index = 2; index < primitive.indices.size(); ++index) {
                    if (index % 2 == 0) {
                        triangle_indices.insert(
                            triangle_indices.end(),
                            {primitive.indices[index - 2],
                             primitive.indices[index - 1],
                             primitive.indices[index]});
                    } else {
                        triangle_indices.insert(
                            triangle_indices.end(),
                            {primitive.indices[index - 1],
                             primitive.indices[index - 2],
                             primitive.indices[index]});
                    }
                }
                break;
            case Assets::ModelPrimitiveMode::TriangleFan:
                for (std::size_t index = 2; index < primitive.indices.size(); ++index) {
                    triangle_indices.insert(
                        triangle_indices.end(),
                        {primitive.indices.front(), primitive.indices[index - 1],
                         primitive.indices[index]});
                }
                break;
            case Assets::ModelPrimitiveMode::Points:
            case Assets::ModelPrimitiveMode::Lines:
            case Assets::ModelPrimitiveMode::LineLoop:
            case Assets::ModelPrimitiveMode::LineStrip:
                error = "The Runtime renderer currently supports triangle primitives only.";
                return false;
            }
            if (triangle_indices.empty()) {
                error = "Model primitive contains no renderable triangles.";
                return false;
            }

            const Assets::ModelMaterial* material = nullptr;
            Assets::ModelMaterial default_material;
            if (primitive.material_index != Assets::InvalidModelIndex) {
                if (primitive.material_index >= resource.asset.materials.size()) {
                    error = "Model primitive references a missing material.";
                    return false;
                }
                material = &resource.asset.materials[primitive.material_index];
            } else {
                material = &default_material;
            }
            if (material->base_color_texcoord >= 8) {
                error = "Material references an unsupported texture coordinate set.";
                return false;
            }

            vertices.reserve(triangle_indices.size());
            for (const auto source_index : triangle_indices) {
                if (source_index >= deformed_vertices.size()) {
                    error = "Model primitive index references a missing vertex.";
                    vertices.clear();
                    return false;
                }
                const auto& source = deformed_vertices[source_index];
                Graphics::Vertex3D vertex;
                vertex.position = source.position;
                vertex.color = source.color *
                    glm::vec3{material->base_color_factor};
                vertex.uv = source.texcoords[material->base_color_texcoord];
                vertex.alpha = source.alpha * material->base_color_factor.a;
                vertex.alpha_cutoff = material->alpha_mode ==
                    Assets::ModelAlphaMode::Mask
                    ? material->alpha_cutoff
                    : 0.0f;
                vertex.normal = source.normal;
                vertex.metallic = material->metallic_factor;
                vertex.roughness = material->roughness_factor;
                vertex.lighting_enabled = 1.0f;
                vertices.push_back(vertex);
            }
            error.clear();
            return true;
        }

        bool SetModelNodeTransform(
            ECS::Entity entity, std::size_t node_index,
            const Assets::ModelPose& pose, std::string& error)
        {
            auto* transform = m_world->TryGetTransform(entity);
            if (transform == nullptr || node_index >= pose.node_uses_matrix.size()) {
                error = "Model node entity or transform is unavailable.";
                return false;
            }
            auto position = pose.node_translations[node_index];
            auto rotation = pose.node_rotations[node_index];
            auto scale = pose.node_scales[node_index];
            if (pose.node_uses_matrix[node_index] != 0) {
                glm::vec3 skew{0.0f};
                glm::vec4 perspective{0.0f, 0.0f, 0.0f, 1.0f};
                if (!glm::decompose(
                        pose.node_local_matrices[node_index], scale, rotation,
                        position, skew, perspective) ||
                    glm::length(skew) > 1.0e-4f ||
                    glm::length(glm::vec3{perspective}) > 1.0e-4f ||
                    std::abs(perspective.w - 1.0f) > 1.0e-4f) {
                    error =
                        "Runtime Transform cannot represent a glTF node matrix with shear or perspective.";
                    return false;
                }
            }
            if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
                !std::isfinite(position.z) || !std::isfinite(rotation.w) ||
                !std::isfinite(rotation.x) || !std::isfinite(rotation.y) ||
                !std::isfinite(rotation.z) || !std::isfinite(scale.x) ||
                !std::isfinite(scale.y) || !std::isfinite(scale.z)) {
                error = "Model node transform contains non-finite values.";
                return false;
            }
            transform->SetLocalPosition(position);
            transform->SetLocalRotation(glm::normalize(rotation));
            transform->SetLocalScale(scale);
            return true;
        }

        bool BuildModelSceneTraversal(
            const Assets::ModelAsset& asset,
            std::vector<std::uint32_t>& traversal, std::string& error) const
        {
            traversal.clear();
            std::vector<std::uint32_t> parents(
                asset.nodes.size(), Assets::InvalidModelIndex);
            for (std::size_t parent = 0; parent < asset.nodes.size(); ++parent) {
                for (const auto child : asset.nodes[parent].children) {
                    if (child >= asset.nodes.size() ||
                        parents[child] != Assets::InvalidModelIndex) {
                        error = "Model scene contains an invalid node hierarchy.";
                        return false;
                    }
                    parents[child] = static_cast<std::uint32_t>(parent);
                }
            }

            std::vector<std::uint32_t> roots;
            if (!asset.scenes.empty()) {
                const auto scene_index =
                    asset.default_scene_index == Assets::InvalidModelIndex
                    ? 0u
                    : asset.default_scene_index;
                if (scene_index >= asset.scenes.size()) {
                    error = "Model default scene index is outside the imported asset.";
                    return false;
                }
                roots = asset.scenes[scene_index].root_nodes;
            } else {
                for (std::size_t node_index = 0;
                     node_index < asset.nodes.size(); ++node_index) {
                    if (parents[node_index] == Assets::InvalidModelIndex) {
                        roots.push_back(static_cast<std::uint32_t>(node_index));
                    }
                }
            }

            std::vector<std::uint8_t> included(asset.nodes.size(), 0);
            std::vector<std::uint32_t> pending;
            for (auto root = roots.rbegin(); root != roots.rend(); ++root) {
                pending.push_back(*root);
            }
            while (!pending.empty()) {
                const auto node_index = pending.back();
                pending.pop_back();
                if (node_index >= asset.nodes.size() || included[node_index] != 0) {
                    error = "Model scene contains an invalid or repeated root node.";
                    traversal.clear();
                    return false;
                }
                included[node_index] = 1;
                traversal.push_back(node_index);
                const auto& children = asset.nodes[node_index].children;
                for (auto child = children.rbegin(); child != children.rend(); ++child) {
                    pending.push_back(*child);
                }
            }
            error.clear();
            return true;
        }

        bool EnsureModelTextures(
            ModelResource& resource, std::vector<std::size_t>& created_indices,
            std::string& error)
        {
            if (resource.textures.size() != resource.asset.textures.size()) {
                resource.textures.resize(resource.asset.textures.size());
            }
            for (std::size_t index = 0; index < resource.asset.textures.size(); ++index) {
                auto& handle = resource.textures[index];
                if (m_services.graphics->IsTextureValid(handle)) {
                    continue;
                }
                const auto& texture = resource.asset.textures[index];
                if (texture.encoded_bytes.empty()) {
                    error = "Imported model texture contains no encoded image bytes.";
                    return false;
                }
                if (texture.mime_type == "image/png") {
                    handle = m_services.graphics->CreateTextureFromPNG(
                        std::span<const std::byte>{texture.encoded_bytes});
                } else if (texture.mime_type == "image/jpeg" ||
                           texture.mime_type == "image/jpg") {
                    handle = m_services.graphics->CreateTextureFromJPEG(
                        std::span<const std::byte>{texture.encoded_bytes});
                } else {
                    error = "Runtime model textures must use PNG or JPEG.";
                    return false;
                }
                if (!m_services.graphics->IsTextureValid(handle)) {
                    error = "Could not upload model texture: " +
                        m_services.graphics->GetLastError();
                    return false;
                }
                created_indices.push_back(index);
            }
            error.clear();
            return true;
        }

        void RollbackModelTextures(
            ModelResource& resource,
            const std::vector<std::size_t>& created_indices,
            std::string& error)
        {
            if (!m_services.graphics) {
                return;
            }
            for (auto index = created_indices.rbegin();
                 index != created_indices.rend(); ++index) {
                auto& texture = resource.textures[*index];
                if (m_services.graphics->IsTextureValid(texture) &&
                    !m_services.graphics->DestroyTexture(texture)) {
                    if (!error.empty()) {
                        error += " ";
                    }
                    error += "Model texture rollback failed: " +
                        m_services.graphics->GetLastError();
                } else {
                    texture = {};
                }
            }
        }

        bool DestroyModelInstanceResources(
            ModelInstance& instance, std::string& error)
        {
            bool succeeded = true;
            if (m_world != nullptr) {
                for (auto entity = instance.owned_entities.rbegin();
                     entity != instance.owned_entities.rend(); ++entity) {
                    if (m_world->IsAlive(*entity) &&
                        !m_world->DestroyEntity(*entity)) {
                        succeeded = false;
                        if (error.empty()) {
                            error = m_world->GetLastError();
                        }
                    }
                }
            }
            if (succeeded && m_services.graphics != nullptr) {
                for (auto primitive = instance.primitives.rbegin();
                     primitive != instance.primitives.rend(); ++primitive) {
                    if (m_services.graphics->IsMeshValid(primitive->mesh) &&
                        !m_services.graphics->DestroyMesh(primitive->mesh)) {
                        succeeded = false;
                        if (error.empty()) {
                            error = m_services.graphics->GetLastError();
                        }
                    } else {
                        primitive->mesh = {};
                    }
                }
            }
            if (succeeded) {
                instance.owned_entities.clear();
                instance.primitives.clear();
                instance.node_entities.clear();
                error.clear();
            }
            return succeeded;
        }

        bool CreateModelInstance(
            ECS::Entity root, std::uint64_t resource_id, std::string& error)
        {
            error.clear();
            if (m_world == nullptr || !m_world->IsAlive(root)) {
                error = "Model root entity is not alive.";
                return false;
            }
            if (m_world->GetRegistry().IsIterating()) {
                error =
                    "Model entities cannot be created during ECS component iteration.";
                return false;
            }
            if (m_world->get_scene_type() !=
                World::scene_type::three_dimensional) {
                error = "Imported models require a 3D scene.";
                return false;
            }
            if (m_services.graphics == nullptr ||
                !m_services.graphics->IsInitialized()) {
                error = "Renderer is unavailable.";
                return false;
            }
            if (m_world->GetRegistry().Has<Graphics::MeshRender>(root) ||
                m_world->GetRegistry().Has<Graphics::MeshRender2D>(root)) {
                error = "Model root entity already has a render component.";
                return false;
            }
            const auto resource_iterator = m_model_resources.find(resource_id);
            if (resource_iterator == m_model_resources.end()) {
                error = "Model resource handle is invalid.";
                return false;
            }
            const auto entity_key = MakeEntityKey(root);
            if (m_model_instances.contains(entity_key)) {
                error = "Entity already owns an imported model instance.";
                return false;
            }

            auto& resource = resource_iterator->second;
            const auto& asset = resource.asset;
            Assets::ModelPose pose;
            if (!Assets::BuildModelPose(asset, pose, error)) {
                return false;
            }

            ModelInstance instance;
            instance.resource_id = resource_id;
            instance.root = root;
            instance.node_entities.resize(asset.nodes.size());
            std::vector<std::size_t> created_texture_indices;
            const auto fail = [&](std::string failure) {
                std::string cleanup_error;
                DestroyModelInstanceResources(instance, cleanup_error);
                RollbackModelTextures(
                    resource, created_texture_indices, cleanup_error);
                if (!cleanup_error.empty()) {
                    failure += " Cleanup also failed: " + cleanup_error;
                }
                error = std::move(failure);
                return false;
            };

            if (!EnsureModelTextures(
                    resource, created_texture_indices, error)) {
                return fail(error);
            }
            std::vector<std::uint32_t> traversal;
            if (!BuildModelSceneTraversal(asset, traversal, error)) {
                return fail(error);
            }
            if (!m_world->TryGetTransform(root)) {
                m_world->AddTransform(root);
            }

            std::vector<std::uint32_t> parents(
                asset.nodes.size(), Assets::InvalidModelIndex);
            for (std::size_t parent = 0; parent < asset.nodes.size(); ++parent) {
                for (const auto child : asset.nodes[parent].children) {
                    if (child >= asset.nodes.size() ||
                        parents[child] != Assets::InvalidModelIndex) {
                        return fail("Model node hierarchy has multiple parents.");
                    }
                    parents[child] = static_cast<std::uint32_t>(parent);
                }
            }

            for (const auto node_index : traversal) {
                const auto& node = asset.nodes[node_index];
                auto name = node.name.empty()
                    ? resource.source_asset_id + "#node/" +
                        std::to_string(node_index)
                    : node.name;
                const auto entity = m_world->CreateEntity(std::move(name));
                if (!m_world->IsAlive(entity)) {
                    return fail("Could not create an entity for a model node.");
                }
                m_world->AddTransform(entity);
                instance.node_entities[node_index] = entity;
                instance.owned_entities.push_back(entity);
            }
            for (const auto node_index : traversal) {
                const auto parent_index = parents[node_index];
                const auto parent_entity = parent_index == Assets::InvalidModelIndex
                    ? root
                    : instance.node_entities[parent_index];
                if (!parent_entity ||
                    !m_world->SetParent(
                        instance.node_entities[node_index], parent_entity)) {
                    return fail("Could not attach a model node to its parent: " +
                        m_world->GetLastError());
                }
                if (!SetModelNodeTransform(
                        instance.node_entities[node_index], node_index,
                        pose, error)) {
                    return fail(error);
                }
            }

            auto& registry = m_world->GetRegistry();
            for (const auto node_index : traversal) {
                const auto& node = asset.nodes[node_index];
                for (const auto primitive_index : node.primitives) {
                    std::vector<glm::mat4> joint_palette;
                    if (node.skin_index != Assets::InvalidModelIndex &&
                        !Assets::BuildSkinPalette(
                            asset, node.skin_index, node_index, pose,
                            joint_palette, error)) {
                        return fail(error);
                    }
                    if (primitive_index >= asset.primitives.size()) {
                        return fail(
                            "Model node references a missing mesh primitive.");
                    }
                    const auto& primitive = asset.primitives[primitive_index];
                    std::vector<Graphics::Vertex3D> vertices;
                    if (!BuildModelRenderVertices(
                            resource, primitive_index,
                            pose.node_morph_weights[node_index], joint_palette,
                            vertices, error)) {
                        return fail(error);
                    }
                    const auto mesh = m_services.graphics->CreateMesh(vertices);
                    if (!m_services.graphics->IsMeshValid(mesh)) {
                        return fail("Could not create a model mesh: " +
                            m_services.graphics->GetLastError());
                    }
                    const auto entity = m_world->CreateEntity(
                        resource.source_asset_id + "#primitive/" +
                        std::to_string(primitive_index));
                    if (!m_world->IsAlive(entity)) {
                        m_services.graphics->DestroyMesh(mesh);
                        return fail("Could not create a model primitive entity.");
                    }
                    m_world->AddTransform(entity);
                    instance.owned_entities.push_back(entity);
                    if (!m_world->SetParent(
                            entity, instance.node_entities[node_index])) {
                        m_services.graphics->DestroyMesh(mesh);
                        return fail("Could not attach a mesh primitive: " +
                            m_world->GetLastError());
                    }

                    auto& render = registry.Emplace<Graphics::MeshRender>(entity);
                    render.mesh = mesh;
                    render.asset_id = resource.source_asset_id;
                    if (primitive.material_index != Assets::InvalidModelIndex) {
                        const auto& material =
                            asset.materials[primitive.material_index];
                        render.alpha_blended =
                            material.alpha_mode == Assets::ModelAlphaMode::Blend ||
                            primitive.alpha_blended;
                        if (material.base_color_texture !=
                            Assets::InvalidModelIndex) {
                            if (material.base_color_texture >= resource.textures.size() ||
                                !m_services.graphics->IsTextureValid(
                                    resource.textures[material.base_color_texture])) {
                                m_services.graphics->DestroyMesh(mesh);
                                return fail(
                                    "Model material references an unavailable base-color texture.");
                            }
                            render.texture =
                                resource.textures[material.base_color_texture];
                        }
                    } else {
                        render.alpha_blended = primitive.alpha_blended;
                    }
                    instance.primitives.push_back({
                        node_index, primitive_index, entity, mesh,
                        node.skin_index != Assets::InvalidModelIndex ||
                            !primitive.morph_targets.empty()});
                }
            }

            const auto [instance_iterator, inserted] =
                m_model_instances.try_emplace(entity_key, std::move(instance));
            static_cast<void>(instance_iterator);
            if (!inserted) {
                return fail("Could not register the model instance for its root entity.");
            }
            error.clear();
            return true;
        }

        bool ApplyModelPose(
            ModelInstance& instance, const Assets::ModelPose& pose,
            bool update_deformed_meshes, std::string& error)
        {
            const auto resource = m_model_resources.find(instance.resource_id);
            if (resource == m_model_resources.end() || m_world == nullptr) {
                error = "Model instance resource or World is unavailable.";
                return false;
            }
            for (std::size_t node_index = 0;
                 node_index < instance.node_entities.size(); ++node_index) {
                const auto entity = instance.node_entities[node_index];
                if (m_world->IsAlive(entity) &&
                    !SetModelNodeTransform(entity, node_index, pose, error)) {
                    return false;
                }
            }
            if (!update_deformed_meshes || instance.primitives.empty()) {
                error.clear();
                return true;
            }
            if (m_services.graphics == nullptr ||
                !m_services.graphics->IsInitialized() ||
                m_world->GetRegistry().IsIterating()) {
                error = "Animated model meshes cannot be updated in the current Runtime phase.";
                return false;
            }

            struct MeshReplacement {
                std::size_t instance_index = 0;
                Graphics::MeshHandle mesh;
            };
            std::vector<MeshReplacement> replacements;
            const auto rollback_replacements = [&] {
                for (const auto& replacement : replacements) {
                    if (m_services.graphics->IsMeshValid(replacement.mesh)) {
                        m_services.graphics->DestroyMesh(replacement.mesh);
                    }
                }
            };
            for (std::size_t index = 0; index < instance.primitives.size(); ++index) {
                const auto& render_primitive = instance.primitives[index];
                if (!render_primitive.needs_deformation ||
                    render_primitive.node_index >= pose.node_morph_weights.size()) {
                    continue;
                }
                const auto& node = resource->second.asset.nodes[
                    render_primitive.node_index];
                std::vector<glm::mat4> joint_palette;
                if (node.skin_index != Assets::InvalidModelIndex &&
                    !Assets::BuildSkinPalette(
                        resource->second.asset, node.skin_index,
                        render_primitive.node_index, pose,
                        joint_palette, error)) {
                    rollback_replacements();
                    return false;
                }
                std::vector<Graphics::Vertex3D> vertices;
                if (!BuildModelRenderVertices(
                        resource->second, render_primitive.primitive_index,
                        pose.node_morph_weights[render_primitive.node_index],
                        joint_palette, vertices, error)) {
                    rollback_replacements();
                    return false;
                }
                const auto mesh = m_services.graphics->CreateMesh(vertices);
                if (!m_services.graphics->IsMeshValid(mesh)) {
                    error = "Could not update an animated model mesh: " +
                        m_services.graphics->GetLastError();
                    rollback_replacements();
                    return false;
                }
                replacements.push_back({index, mesh});
            }

            auto& registry = m_world->GetRegistry();
            for (const auto& replacement : replacements) {
                const auto entity =
                    instance.primitives[replacement.instance_index].entity;
                if (registry.TryGet<Graphics::MeshRender>(entity) == nullptr) {
                    error = "Animated model render component is unavailable.";
                    rollback_replacements();
                    return false;
                }
            }
            for (const auto& replacement : replacements) {
                auto& render_primitive =
                    instance.primitives[replacement.instance_index];
                const auto old_mesh = render_primitive.mesh;
                render_primitive.mesh = replacement.mesh;
                registry.TryGet<Graphics::MeshRender>(render_primitive.entity)->mesh =
                    replacement.mesh;
                if (m_services.graphics->IsMeshValid(old_mesh) &&
                    !m_services.graphics->DestroyMesh(old_mesh)) {
                    error = "Could not release a replaced model mesh: " +
                        m_services.graphics->GetLastError();
                    return false;
                }
            }
            error.clear();
            return true;
        }

        bool UpdateModelInstances(float delta_seconds, std::string& error)
        {
            if (m_world == nullptr) {
                error = "World is unavailable for Runtime model updates.";
                return false;
            }
            for (auto instance = m_model_instances.begin();
                 instance != m_model_instances.end();) {
                if (!m_world->IsAlive(instance->second.root)) {
                    if (!DestroyModelInstanceResources(instance->second, error)) {
                        return false;
                    }
                    instance = m_model_instances.erase(instance);
                    continue;
                }
                auto& model_instance = instance->second;
                if (model_instance.reset_pose) {
                    const auto resource =
                        m_model_resources.find(model_instance.resource_id);
                    Assets::ModelPose pose;
                    if (resource == m_model_resources.end() ||
                        !Assets::BuildModelPose(
                            resource->second.asset, pose, error) ||
                        !ApplyModelPose(model_instance, pose, true, error)) {
                        return false;
                    }
                    model_instance.reset_pose = false;
                }
                if (!model_instance.playing ||
                    !model_instance.animation_index) {
                    ++instance;
                    continue;
                }
                const auto resource =
                    m_model_resources.find(model_instance.resource_id);
                if (resource == m_model_resources.end() ||
                    *model_instance.animation_index >=
                        resource->second.asset.animations.size()) {
                    error = "Playing model animation resource is unavailable.";
                    return false;
                }
                const auto& animation = resource->second.asset.animations[
                    *model_instance.animation_index];
                float duration = 0.0f;
                for (const auto& sampler : animation.samplers) {
                    if (!sampler.input_times.empty()) {
                        duration = std::max(
                            duration, sampler.input_times.back());
                    }
                }
                if (!std::isfinite(delta_seconds) || delta_seconds < 0.0f ||
                    !std::isfinite(duration) || duration <= 0.0f) {
                    error = "Model animation has invalid timing data.";
                    return false;
                }
                model_instance.animation_time += delta_seconds;
                if (!std::isfinite(model_instance.animation_time)) {
                    error = "Model animation time exceeded the supported range.";
                    return false;
                }
                if (model_instance.looping) {
                    model_instance.animation_time = std::fmod(
                        model_instance.animation_time, duration);
                } else if (model_instance.animation_time >= duration) {
                    model_instance.animation_time = duration;
                    model_instance.playing = false;
                }
                Assets::ModelPose pose;
                if (!Assets::SampleModelAnimation(
                        resource->second.asset,
                        *model_instance.animation_index,
                        model_instance.animation_time, pose, error) ||
                    !ApplyModelPose(model_instance, pose, true, error)) {
                    return false;
                }
                ++instance;
            }
            error.clear();
            return true;
        }

        bool DestroyAllModelInstances(std::string& error)
        {
            for (auto instance = m_model_instances.begin();
                 instance != m_model_instances.end();) {
                if (!DestroyModelInstanceResources(instance->second, error)) {
                    return false;
                }
                instance = m_model_instances.erase(instance);
            }
            error.clear();
            return true;
        }

        bool DestroyAllModelTextures(std::string& error)
        {
            if (m_services.graphics != nullptr) {
                for (auto& [resource_id, resource] : m_model_resources) {
                    static_cast<void>(resource_id);
                    for (auto& texture : resource.textures) {
                        if (m_services.graphics->IsTextureValid(texture) &&
                            !m_services.graphics->DestroyTexture(texture)) {
                            error = "Could not release a model texture: " +
                                m_services.graphics->GetLastError();
                            return false;
                        }
                        texture = {};
                    }
                }
            }
            m_model_resources.clear();
            error.clear();
            return true;
        }

        bool EnsureScriptQuad(
            Graphics::MeshHandle& mesh, std::string& error)
        {
            if (!m_services.graphics ||
                !m_services.graphics->IsInitialized()) {
                error = "Renderer is unavailable.";
                return false;
            }
            if (!m_services.graphics->IsMeshValid(m_script_quad_mesh)) {
                constexpr std::array<Graphics::Vertex2D, 6> vertices{{
                    {{-50.0f, -50.0f}, glm::vec4{1.0f}, {0.0f, 0.0f}},
                    {{50.0f, -50.0f}, glm::vec4{1.0f}, {1.0f, 0.0f}},
                    {{50.0f, 50.0f}, glm::vec4{1.0f}, {1.0f, 1.0f}},
                    {{-50.0f, -50.0f}, glm::vec4{1.0f}, {0.0f, 0.0f}},
                    {{50.0f, 50.0f}, glm::vec4{1.0f}, {1.0f, 1.0f}},
                    {{-50.0f, 50.0f}, glm::vec4{1.0f}, {0.0f, 1.0f}}
                }};
                m_script_quad_mesh =
                    m_services.graphics->CreateMesh2D(vertices);
            }
            if (!m_services.graphics->IsMeshValid(m_script_quad_mesh)) {
                error = "Could not create the script 2D quad: " +
                        m_services.graphics->GetLastError();
                return false;
            }
            mesh = m_script_quad_mesh;
            error.clear();
            return true;
        }

        static bool IsValidTint(const glm::vec4& tint)
        {
            return IsFinite(tint) &&
                   !glm::any(glm::lessThan(tint, glm::vec4{0.0f})) &&
                   !glm::any(glm::greaterThan(tint, glm::vec4{1.0f}));
        }

        sol::table CreateStratiumModule()
        {
            auto module = m_lua.create_table();
            module["Core"] = CreateCoreModule();
            module["ECS"] = CreateECSModule();
            module["Entity"] = CreateEntityModule();
            module["Transform"] = CreateTransformModule();
            module["Math"] = CreateMathModule();
            module["Input"] = CreateInputModule();
            module["Audio"] = CreateAudioModule();
            module["Physics"] = CreatePhysicsModule();
            module["Assets"] = CreateAssetsModule();
            module["Graphics"] = CreateGraphicsModule();
            module["Scene"] = CreateSceneModule();
            module["Runtime"] = CreateRuntimeModule();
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
            m_lua.new_usertype<glm::vec2>(
                "Vec2",
                sol::constructors<glm::vec2(), glm::vec2(float, float)>(),
                "x", &glm::vec2::x,
                "y", &glm::vec2::y);
            m_lua.new_usertype<glm::vec3>(
                "Vec3",
                sol::constructors<glm::vec3(), glm::vec3(float, float, float)>(),
                "x", &glm::vec3::x,
                "y", &glm::vec3::y,
                "z", &glm::vec3::z);
            m_lua.new_usertype<glm::vec4>(
                "Vec4",
                sol::constructors<
                    glm::vec4(), glm::vec4(float, float, float, float)>(),
                "x", &glm::vec4::x,
                "y", &glm::vec4::y,
                "z", &glm::vec4::z,
                "w", &glm::vec4::w);
            m_lua.new_usertype<glm::quat>(
                "Quat",
                sol::constructors<
                    glm::quat(), glm::quat(float, float, float, float)>(),
                "w", &glm::quat::w,
                "x", &glm::quat::x,
                "y", &glm::quat::y,
                "z", &glm::quat::z);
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
            std::string_view asset_id, float delta_seconds,
            std::string_view callback, std::string& error)
        {
            if (!function.valid()) {
                return true;
            }
            auto* lua_state = m_lua.lua_state();
            m_heap_allocator.ClearQuotaExceeded();
            InstructionsRemaining = MaximumInstructionsPerCall;
            lua_sethook(
                lua_state, &InstructionBudgetHook, LUA_MASKCOUNT,
                InstructionHookGranularity);
            const auto result = function(entity, delta_seconds);
            lua_sethook(lua_state, nullptr, 0, 0);
            InstructionsRemaining = 0;
            if (!result.valid()) {
                error = ContextualError(
                    asset_id, entity, callback, ResultError(result));
                m_heap_allocator.ClearQuotaExceeded();
                return false;
            }
            m_heap_allocator.ClearQuotaExceeded();
            return true;
        }

        bool InvokeReload(
            sol::protected_function& function, ECS::Entity entity,
            std::string_view asset_id, const sol::object& state,
            std::string_view callback, std::string& error)
        {
            auto* lua_state = m_lua.lua_state();
            m_heap_allocator.ClearQuotaExceeded();
            InstructionsRemaining = MaximumInstructionsPerCall;
            lua_sethook(
                lua_state, &InstructionBudgetHook, LUA_MASKCOUNT,
                InstructionHookGranularity);
            const auto result = function(entity, state);
            lua_sethook(lua_state, nullptr, 0, 0);
            InstructionsRemaining = 0;
            if (!result.valid()) {
                error = ContextualError(
                    asset_id, entity, callback, ResultError(result));
                m_heap_allocator.ClearQuotaExceeded();
                return false;
            }
            m_heap_allocator.ClearQuotaExceeded();
            return true;
        }

        bool InvokeCollision(
            sol::protected_function& function, ECS::Entity entity,
            std::string_view asset_id, const sol::table& event,
            std::string_view callback, std::string& error)
        {
            if (!function.valid()) {
                return true;
            }
            auto* lua_state = m_lua.lua_state();
            m_heap_allocator.ClearQuotaExceeded();
            InstructionsRemaining = MaximumInstructionsPerCall;
            lua_sethook(
                lua_state, &InstructionBudgetHook, LUA_MASKCOUNT,
                InstructionHookGranularity);
            const auto result = function(entity, event);
            lua_sethook(lua_state, nullptr, 0, 0);
            InstructionsRemaining = 0;
            if (!result.valid()) {
                error = ContextualError(
                    asset_id, entity, callback, ResultError(result));
                m_heap_allocator.ClearQuotaExceeded();
                return false;
            }
            m_heap_allocator.ClearQuotaExceeded();
            return true;
        }

        void DispatchPhysicsEvents()
        {
            struct CollisionInvocation {
                ECS::Entity receiver;
                ECS::Entity other;
                bool began = false;
                bool is_2d = false;
            };
            std::vector<CollisionInvocation> invocations;
            bool overflowed_3d = false;
            bool overflowed_2d = false;

            if (m_services.physics) {
                auto batch = m_services.physics->ConsumeContactEvents();
                overflowed_3d = batch.overflowed;
                for (const auto& event : batch.events) {
                    const auto first = FindEntity(event.first);
                    const auto second = FindEntity(event.second);
                    const bool began =
                        event.type == Physics::ContactEventType::Begin;
                    if (first) {
                        invocations.push_back({first, second, began, false});
                    }
                    if (second) {
                        invocations.push_back({second, first, began, false});
                    }
                }
            }
            if (m_services.physics_2d) {
                auto batch = m_services.physics_2d->ConsumeContactEvents();
                overflowed_2d = batch.overflowed;
                for (const auto& event : batch.events) {
                    const auto first = FindEntity(event.first);
                    const auto second = FindEntity(event.second);
                    const bool began =
                        event.type == Physics::Contact2DEventType::Begin;
                    if (first) {
                        invocations.push_back({first, second, began, true});
                    }
                    if (second) {
                        invocations.push_back({second, first, began, true});
                    }
                }
            }
            std::sort(
                invocations.begin(), invocations.end(),
                [](const CollisionInvocation& left,
                   const CollisionInvocation& right) {
                    return std::tuple{
                               left.receiver.index, left.receiver.generation,
                               left.other.index, left.other.generation,
                               left.is_2d, left.began} <
                           std::tuple{
                               right.receiver.index, right.receiver.generation,
                               right.other.index, right.other.generation,
                               right.is_2d, right.began};
                });
            if (overflowed_3d || overflowed_2d) {
                m_last_error = "Physics contact event queue overflowed; events were dropped.";
            }

            for (const auto& invocation : invocations) {
                if (!m_world->IsAlive(invocation.receiver)) {
                    continue;
                }
                const auto key = MakeEntityKey(invocation.receiver);
                const auto found = m_instances.find(key);
                if (found == m_instances.end() ||
                    !found->second->enabled ||
                    !found->second->on_collision.valid()) {
                    continue;
                }
                auto& instance = *found->second;
                auto event = m_lua.create_table();
                event["type"] = invocation.began ? "begin" : "end";
                event["dimension"] = invocation.is_2d ? "2d" : "3d";
                if (invocation.other) {
                    event["other"] = invocation.other;
                }
                m_invoking_entities.insert(key);
                const bool callback_succeeded = InvokeCollision(
                    instance.on_collision, invocation.receiver,
                    instance.asset_id, event, "on_collision", instance.error);
                m_invoking_entities.erase(key);
                if (m_pending_destroy_entities.erase(key) != 0) {
                    FlushDeferredCommands();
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
                m_deferred_commands.Enqueue(
                    [this, entity](ECS::Registry&) {
                        DestroyEntityNow(entity);
                    });
                return true;
            }
            return DestroyEntityNow(entity);
        }

        void FlushDeferredCommands()
        {
            if (!m_world || m_deferred_commands.PendingCount() == 0) {
                return;
            }
            try {
                while (m_deferred_commands.PendingCount() != 0) {
                    const auto executed =
                        m_deferred_commands.Flush(m_world->GetRegistry());
                    if (executed == 0) {
                        break;
                    }
                }
            } catch (const std::exception& exception) {
                m_last_error = "Could not flush deferred Lua entity commands: " +
                               std::string{exception.what()};
            }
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

        static bool IsFinite(const glm::vec2& value)
        {
            return std::isfinite(value.x) && std::isfinite(value.y);
        }

        static bool IsFinite(const glm::vec3& value)
        {
            return std::isfinite(value.x) && std::isfinite(value.y) &&
                   std::isfinite(value.z);
        }

        static bool IsFinite(const glm::vec4& value)
        {
            return std::isfinite(value.x) && std::isfinite(value.y) &&
                   std::isfinite(value.z) && std::isfinite(value.w);
        }

        static Uint8 ParseMouseButton(const std::string& name)
        {
            std::string normalized = name;
            std::transform(
                normalized.begin(), normalized.end(), normalized.begin(),
                [](unsigned char character) {
                    return static_cast<char>(std::tolower(character));
                });
            if (normalized == "left") {
                return SDL_BUTTON_LEFT;
            }
            if (normalized == "middle") {
                return SDL_BUTTON_MIDDLE;
            }
            if (normalized == "right") {
                return SDL_BUTTON_RIGHT;
            }
            if (normalized == "x1") {
                return SDL_BUTTON_X1;
            }
            if (normalized == "x2") {
                return SDL_BUTTON_X2;
            }
            throw sol::error(
                "Unknown mouse button; expected left, middle, right, x1, or x2.");
        }

        bool ResolveProjectAsset(
            const std::string& asset_id,
            std::initializer_list<std::string_view> allowed_extensions,
            std::uintmax_t maximum_bytes,
            std::filesystem::path& path, std::string& relative_path,
            std::string& error) const
        {
            constexpr std::string_view AssetPrefix = "assets/";
            if (!asset_id.starts_with(AssetPrefix) ||
                asset_id.size() <= AssetPrefix.size() ||
                asset_id.find('\\') != std::string::npos ||
                asset_id.find('\0') != std::string::npos) {
                error = "Asset ID must be a safe project-relative assets/... path.";
                return false;
            }
            auto relative = std::filesystem::path(
                asset_id.substr(AssetPrefix.size()));
            if (relative.is_absolute() || relative.has_root_name() ||
                std::any_of(
                    relative.begin(), relative.end(), [](const auto& component) {
                        return component == "." || component == "..";
                    })) {
                error = "Asset ID contains an invalid path component.";
                return false;
            }
            if (m_asset_root.empty()) {
                error = "Project asset root is unavailable.";
                return false;
            }

            auto extension = relative.extension().string();
            std::transform(
                extension.begin(), extension.end(), extension.begin(),
                [](unsigned char character) {
                    return static_cast<char>(std::tolower(character));
                });
            if (std::none_of(
                    allowed_extensions.begin(), allowed_extensions.end(),
                    [&extension](std::string_view allowed) {
                        return extension == allowed;
                    })) {
                error = "Asset type is not available to this Lua API.";
                return false;
            }

            std::error_code filesystem_error;
            const auto root =
                std::filesystem::weakly_canonical(m_asset_root, filesystem_error);
            if (filesystem_error) {
                error = "Could not resolve project asset root: " +
                        filesystem_error.message();
                return false;
            }
            path = std::filesystem::weakly_canonical(
                root / relative, filesystem_error);
            if (filesystem_error) {
                error = "Could not resolve asset path: " +
                        filesystem_error.message();
                return false;
            }
            const auto contained = path.lexically_relative(root);
            if (contained.empty() || contained.is_absolute() ||
                *contained.begin() == "..") {
                error = "Asset path resolves outside the project asset root.";
                return false;
            }
            const auto size = std::filesystem::file_size(path, filesystem_error);
            if (filesystem_error) {
                error = "Could not inspect asset size: " +
                        filesystem_error.message();
                return false;
            }
            if (size > maximum_bytes) {
                error = "Asset exceeds the size limit for this Lua API.";
                return false;
            }
            relative_path = relative.generic_string();
            return true;
        }

        Audio::SoundHandle LoadAudioSound(
            const std::string& asset_id, std::string& error)
        {
            if (!m_services.audio) {
                error = "Audio module is unavailable.";
                return {};
            }
            const auto cached = m_audio_sounds.find(asset_id);
            if (cached != m_audio_sounds.end()) {
                return cached->second;
            }
            std::filesystem::path path;
            std::string relative_path;
            if (!ResolveProjectAsset(
                    asset_id, {".wav", ".ogg"},
                    MaximumScriptAudioAssetBytes, path, relative_path, error)) {
                return {};
            }
            const auto handle = m_services.audio->LoadSound(path.string());
            if (!handle) {
                error = m_services.audio->GetLastError();
                return {};
            }
            m_audio_sounds.emplace(asset_id, handle);
            return handle;
        }

        void UnloadAudioSounds()
        {
            if (m_services.audio) {
                for (const auto& [asset_id, sound] : m_audio_sounds) {
                    (void)asset_id;
                    if (!m_services.audio->UnloadSound(sound) &&
                        m_last_error.empty()) {
                        m_last_error = m_services.audio->GetLastError();
                    }
                }
            }
            m_audio_sounds.clear();
        }

        ECS::Entity FindEntity(Physics::BodyHandle handle) const
        {
            ECS::Entity result;
            if (!m_world) {
                return result;
            }
            m_world->GetRegistry().Each<RigidBody>(
                [&result, handle](ECS::Entity entity, RigidBody& body) {
                    const auto candidate = body.GetHandle();
                    if (candidate.index == handle.index &&
                        candidate.generation == handle.generation) {
                        result = entity;
                    }
                });
            return result;
        }

        ECS::Entity FindEntity(Physics::Body2DHandle handle) const
        {
            ECS::Entity result;
            if (!m_world) {
                return result;
            }
            m_world->GetRegistry().Each<RigidBody2D>(
                [&result, handle](ECS::Entity entity, RigidBody2D& body) {
                    const auto candidate = body.GetHandle();
                    if (candidate.index == handle.index &&
                        candidate.generation == handle.generation) {
                        result = entity;
                    }
                });
            return result;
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
                instance->error = ContextualError(
                    *instance, "load", m_last_error);
                m_last_error = instance->error;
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
                active_instance.on_start, entity, active_instance.asset_id,
                0.0f, "on_start", active_instance.error);
            m_invoking_entities.erase(key);
            if (m_pending_destroy_entities.erase(key) != 0) {
                FlushDeferredCommands();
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

            const auto used_bytes = m_heap_allocator.UsedBytes();
            if (used_bytes > LuaHeapQuotaBytes ||
                LuaHeapQuotaBytes - used_bytes <
                    LuaEnvironmentReserveBytes) {
                m_last_error = QuotaExceededMessage(
                    "insufficient remaining heap to prepare a script environment.");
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
                             instance.on_reload, error) ||
                !GetCallback(instance.environment, "on_collision",
                             instance.on_collision, error)) {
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
            if (!m_initialized || !m_scripts_running || !m_world ||
                !std::isfinite(delta_seconds) ||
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
                const bool callback_succeeded = Invoke(
                    callback, instance.entity, instance.asset_id,
                    delta_seconds,
                    fixed_update ? "on_tick" : "on_update",
                    instance.error);
                m_invoking_entities.erase(key);
                if (m_pending_destroy_entities.erase(key) != 0) {
                    FlushDeferredCommands();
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

        Detail::LuaHeapAllocator m_heap_allocator{LuaHeapQuotaBytes};
        sol::state m_lua{
            sol::default_at_panic, Detail::LuaHeapAllocator::Reallocate,
            &m_heap_allocator};
        World* m_world = nullptr;
        ScriptServices m_services;
        std::filesystem::path m_asset_root;
        std::unordered_map<std::string, Audio::SoundHandle> m_audio_sounds;
        std::unordered_map<std::string, Graphics::TextureHandle> m_script_textures;
        std::unordered_map<std::uint64_t, ModelResource> m_model_resources;
        std::unordered_map<std::uint64_t, ModelInstance> m_model_instances;
        Graphics::MeshHandle m_script_quad_mesh;
        std::unordered_map<std::uint64_t, std::unique_ptr<RuntimeInstance>>
            m_instances;
        std::unordered_set<std::uint64_t> m_destroying_entities;
        std::unordered_set<std::uint64_t> m_invoking_entities;
        std::unordered_set<std::uint64_t> m_pending_destroy_entities;
        ECS::DeferredCommands m_deferred_commands;
        std::chrono::steady_clock::time_point m_last_reload_poll{};
        std::uint64_t m_next_model_resource_id = 1;
        sol::protected_function m_application_init;
        sol::protected_function m_application_update;
        sol::protected_function m_application_draw;
        sol::protected_function m_application_quit;
        bool m_initialized = false;
        bool m_scripts_running = false;
        bool m_application_loaded = false;
        bool m_application_started = false;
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
        return m_impl && m_impl->Initialize(world, {}, config);
    }

    bool ScriptEngine::Initialize(
        World& world, const ScriptServices& services,
        const ScriptConfig& config)
    {
        return m_impl && m_impl->Initialize(world, services, config);
    }

    bool ScriptEngine::Execute(std::string_view source, std::string_view chunk_name)
    {
        return m_impl && m_impl->Execute(source, chunk_name);
    }

    bool ScriptEngine::ExecuteFile(const std::string& path)
    {
        return m_impl && m_impl->ExecuteFile(path);
    }

    bool ScriptEngine::LoadApplicationFile(const std::filesystem::path& path)
    {
        return m_impl && m_impl->LoadApplicationFile(path);
    }

    bool ScriptEngine::StartApplication()
    {
        return m_impl && m_impl->StartApplication();
    }

    bool ScriptEngine::UpdateApplication(float delta_seconds)
    {
        return m_impl && m_impl->UpdateApplication(delta_seconds);
    }

    bool ScriptEngine::DrawApplication()
    {
        return m_impl && m_impl->DrawApplication();
    }

    bool ScriptEngine::StopApplication()
    {
        return m_impl && m_impl->StopApplication();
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
