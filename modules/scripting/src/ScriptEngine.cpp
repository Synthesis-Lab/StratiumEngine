#include "StratiumEngine/Scripting/ScriptEngine.hpp"

#include "StratiumEngine/Assets/AnimationSampler.hpp"
#include "StratiumEngine/Assets/AssetManager.hpp"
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
#include "StratiumEngine/Physics/Physics2DWorld.hpp"
#include "StratiumEngine/Physics/PhysicsWorld.hpp"
#include "LuaCApi.hpp"
#include "LuaHeapAllocator.hpp"
#include "ScriptEngineAssetsBindings.hpp"
#include "ScriptEngineAudioBindings.hpp"
#include "ScriptEngineGraphicsBindings.hpp"
#include "ScriptEngineModelState.hpp"
#include "ScriptEnginePhysicsBindings.hpp"
#include "ScriptEngineSystemBindings.hpp"
#include "ScriptEngineWorldBindings.hpp"

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/matrix_decompose.hpp>
#undef GLM_ENABLE_EXPERIMENTAL
extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#if defined(STRATIUM_SCRIPTING_LUAJIT)
#include <luajit.h>
#endif
}

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <initializer_list>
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
    using Detail::ModelInstance;
    using Detail::ModelInstanceMap;
    using Detail::ModelPrimitiveInstance;
    using Detail::ModelResource;
    using Detail::ModelResourceMap;

    namespace {

        constexpr std::size_t MaximumScriptBytes = 1024u * 1024u;
        constexpr std::size_t LuaHeapQuotaBytes = 64u * 1024u * 1024u;
        constexpr std::size_t LuaEnvironmentReserveBytes = 256u * 1024u;
        constexpr int InstructionHookGranularity = 1000;
        constexpr std::uint64_t MaximumInstructionsPerCall = 200'000;
        constexpr std::uintmax_t MaximumScriptAudioAssetBytes = 128u * 1024u * 1024u;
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

        std::int64_t RequireDslInteger(
            std::string_view type, double value)
        {
            if (!std::isfinite(value) || std::trunc(value) != value) {
                throw std::runtime_error(
                    "DSL integer operation requires an integral value.");
            }
            const double minimum = type == "i32" ? -2147483648.0 : 0.0;
            const double maximum = type == "i32"
                ? 2147483647.0 : 4294967295.0;
            if ((type != "i32" && type != "u32") ||
                value < minimum || value > maximum) {
                throw std::runtime_error(
                    "DSL integer value is outside its declared type range.");
            }
            return static_cast<std::int64_t>(value);
        }

        double CheckDslIntegerResult(std::string_view type, double value)
        {
            static_cast<void>(RequireDslInteger(type, value));
            return value;
        }

        double DslIntegerOperation(
            std::string_view type, std::string_view operation,
            double left_value, double right_value)
        {
            const auto left = RequireDslInteger(type, left_value);
            const auto right = RequireDslInteger(type, right_value);
            double result = 0.0;
            if (operation == "+") {
                result = left_value + right_value;
            } else if (operation == "-") {
                result = left_value - right_value;
            } else if (operation == "*") {
                result = left_value * right_value;
            } else if (operation == "/") {
                if (right == 0) {
                    throw std::runtime_error(
                        "DSL integer division by zero.");
                }
                result = static_cast<double>(left / right);
            } else if (operation == "%") {
                if (right == 0) {
                    throw std::runtime_error(
                        "DSL integer remainder by zero.");
                }
                result = static_cast<double>(left % right);
            } else {
                throw std::runtime_error(
                    "DSL integer operation is not supported.");
            }
            return CheckDslIntegerResult(type, result);
        }

        double DslFloatOperation(
            std::string_view type, std::string_view operation,
            double left, double right)
        {
            double result = 0.0;
            if (operation == "+") {
                result = left + right;
            } else if (operation == "-") {
                result = left - right;
            } else if (operation == "*") {
                result = left * right;
            } else if (operation == "/") {
                result = left / right;
            } else if (operation == "%") {
                result = std::fmod(left, right);
            } else {
                throw std::runtime_error(
                    "DSL floating-point operation is not supported.");
            }
            return type == "f32"
                ? static_cast<double>(static_cast<float>(result))
                : result;
        }

        double DslNumericCast(std::string_view type, double value)
        {
            if (type == "i32" || type == "u32") {
                return CheckDslIntegerResult(type, value);
            }
            if (type == "f32") {
                return static_cast<double>(static_cast<float>(value));
            }
            if (type == "f64") {
                return value;
            }
            throw std::runtime_error(
                "DSL numeric cast target is not supported.");
        }

        double DslNumericNegate(std::string_view type, double value)
        {
            if (type == "i32" || type == "u32") {
                static_cast<void>(RequireDslInteger(type, value));
                return CheckDslIntegerResult(type, -value);
            }
            if (type == "f32") {
                return static_cast<double>(static_cast<float>(-value));
            }
            if (type == "f64") {
                return -value;
            }
            throw std::runtime_error(
                "DSL unary negation type is not supported.");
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

        void OpenLuaLibrary(
            lua_State* state, lua_CFunction open_fn, const char* name)
        {
#if defined(LUA_VERSION_NUM) && LUA_VERSION_NUM >= 502
            luaL_requiref(state, name, open_fn, 1);
            lua_pop(state, 1);
#else
            lua_pushcfunction(state, open_fn);
            lua_pushstring(state, name);
            lua_call(state, 1, 0);
#endif
        }

        void ClearGlobal(lua_State* state, const char* name)
        {
            lua_pushnil(state);
            lua_setglobal(state, name);
        }

        void CopyLibraryIntoEnvironment(
            lua_State* state, int env_index, const char* library_name)
        {
            const int abs_env = Detail::AbsIndex(state, env_index);
            lua_getglobal(state, library_name);
            if (!lua_istable(state, -1)) {
                lua_pop(state, 1);
                return;
            }
            const int global_table = lua_gettop(state);
            lua_newtable(state);
            const int local_table = lua_gettop(state);
            lua_pushnil(state);
            while (lua_next(state, global_table) != 0) {
                lua_pushvalue(state, -2);
                lua_pushvalue(state, -2);
                lua_rawset(state, local_table);
                lua_pop(state, 1);
            }
            lua_setfield(state, abs_env, library_name);
            lua_pop(state, 1);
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
            Detail::LuaRef environment;
            Detail::LuaRef on_start;
            Detail::LuaRef on_tick;
            Detail::LuaRef on_update;
            Detail::LuaRef on_destroy;
            Detail::LuaRef on_save;
            Detail::LuaRef on_reload;
            Detail::LuaRef on_collision;
            std::string error;
            bool enabled = false;
        };

        ~Impl()
        {
            CloseLuaState();
        }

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
#if !defined(STRATIUM_SCRIPTING_LUAJIT)
            if (config.dsl_runtime) {
                m_last_error =
                    "DSL applications require the LuaJIT 2.1 backend; "
                    "PUC Lua is not supported.";
                return false;
            }
#endif

            if (!m_lua) {
                m_lua = lua_newstate(
                    Detail::LuaHeapAllocator::Reallocate, &m_heap_allocator);
                if (!m_lua) {
                    m_last_error = "Could not allocate Lua VM state.";
                    return false;
                }
            }

#if defined(STRATIUM_SCRIPTING_LUAJIT)
            if (config.dsl_runtime && config.disable_luajit_jit &&
                luaJIT_setmode(
                    m_lua, 0,
                    LUAJIT_MODE_ENGINE | LUAJIT_MODE_OFF) == 0) {
                m_last_error =
                    "LuaJIT could not switch to interpreter-only mode.";
                return false;
            }
#endif
            OpenLuaLibrary(m_lua, &luaopen_base, "_G");
            if (!config.dsl_runtime && config.open_math_library) {
                OpenLuaLibrary(m_lua, &luaopen_math, LUA_MATHLIBNAME);
            }
            if (!config.dsl_runtime && config.open_string_library) {
                OpenLuaLibrary(m_lua, &luaopen_string, LUA_STRLIBNAME);
            }
            if (!config.dsl_runtime && config.open_table_library) {
                OpenLuaLibrary(m_lua, &luaopen_table, LUA_TABLIBNAME);
            }

            ClearGlobal(m_lua, "dofile");
            ClearGlobal(m_lua, "loadfile");
            ClearGlobal(m_lua, "load");
            ClearGlobal(m_lua, "getfenv");
            ClearGlobal(m_lua, "setfenv");
            ClearGlobal(m_lua, "collectgarbage");
            ClearGlobal(m_lua, "package");
            ClearGlobal(m_lua, "io");
            ClearGlobal(m_lua, "os");
            ClearGlobal(m_lua, "debug");

            m_world = &world;
            m_services = services;
            if (m_services.assets && m_services.assets->IsInitialized()) {
                m_asset_root = m_services.assets->GetRootDirectory();
            }
            Detail::RegisterBuiltinTypes(m_lua);
            if (!config.dsl_runtime) {
                Detail::PushCppFunction(m_lua, [this](lua_State* state) {
                    const std::string name = Detail::CheckString(state, 1);
                    return PushResolvedModule(state, name);
                });
                lua_setglobal(m_lua, "_stratium_resolve_module");
                constexpr std::string_view require_script = R"(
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
                )";
                if (!ExecuteTextChunk(
                        require_script, "[Stratium require]", nullptr,
                        m_last_error)) {
                    return false;
                }
            }
            m_dsl_runtime = config.dsl_runtime;
            m_initialized = true;
            m_last_error.clear();
            return true;
        }

        bool InvokeDestroy(RuntimeInstance& instance, std::string& error)
        {
            if (!instance.on_destroy.IsValid()) {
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
            if (m_dsl_runtime) {
                m_last_error =
                    "Raw Lua execution is disabled in the DSL runtime.";
                return false;
            }

            if (!ExecuteTextChunk(source, chunk_name, nullptr, m_last_error)) {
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
            if (m_dsl_runtime) {
                m_last_error =
                    "DSL applications must load compiler-generated source.";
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

        bool LoadApplicationSource(
            std::string_view source, std::string_view chunk_name)
        {
            if (!m_initialized) {
                m_last_error = "Scripting engine is not initialized.";
                return false;
            }
            if (!m_dsl_runtime) {
                m_last_error =
                    "Generated application source is reserved for the DSL runtime.";
                return false;
            }
            if (m_application_loaded) {
                m_last_error = "DSL application is already loaded.";
                return false;
            }

            if (!PushDslApi()) {
                return false;
            }
            const int api_index = lua_gettop(m_lua);
            lua_newtable(m_lua);
            int env_index = lua_gettop(m_lua);
            lua_pushvalue(m_lua, api_index);
            lua_setfield(m_lua, env_index, "__stratium_dsl_api");
            lua_remove(m_lua, api_index);
            env_index = lua_gettop(m_lua);

            Detail::SetTableFunction(
                m_lua, env_index, "__stratium_dsl_cast", [](lua_State* state) {
                    lua_pushnumber(
                        state,
                        DslNumericCast(
                            Detail::CheckString(state, 1),
                            Detail::CheckDouble(state, 2)));
                    return 1;
                });
            Detail::SetTableFunction(
                m_lua, env_index, "__stratium_dsl_integer",
                [](lua_State* state) {
                    lua_pushnumber(
                        state,
                        DslIntegerOperation(
                            Detail::CheckString(state, 1),
                            Detail::CheckString(state, 2),
                            Detail::CheckDouble(state, 3),
                            Detail::CheckDouble(state, 4)));
                    return 1;
                });
            Detail::SetTableFunction(
                m_lua, env_index, "__stratium_dsl_float",
                [](lua_State* state) {
                    lua_pushnumber(
                        state,
                        DslFloatOperation(
                            Detail::CheckString(state, 1),
                            Detail::CheckString(state, 2),
                            Detail::CheckDouble(state, 3),
                            Detail::CheckDouble(state, 4)));
                    return 1;
                });
            Detail::SetTableFunction(
                m_lua, env_index, "__stratium_dsl_negate",
                [](lua_State* state) {
                    lua_pushnumber(
                        state,
                        DslNumericNegate(
                            Detail::CheckString(state, 1),
                            Detail::CheckDouble(state, 2)));
                    return 1;
                });
            m_application_environment = Detail::LuaRef::FromStackPop(m_lua);

            if (!ExecuteTextChunk(
                    source, chunk_name, &m_application_environment,
                    m_last_error)) {
                ResetApplicationCallbacks();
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

            Detail::LuaRef state;
            if (current.enabled && current.on_save.IsValid()) {
                m_invoking_entities.insert(MakeEntityKey(entity));
                std::string save_error;
                const bool saved = CallSave(
                    current.on_save, entity, state, save_error);
                if (FinishInvocation(entity)) {
                    m_last_error = ContextualError(
                        replacement->asset_id, entity, "hot-reload/on_save",
                        "Lua entity was destroyed during on_save.");
                    return false;
                }
                if (!saved) {
                    current.error = ContextualError(
                        current, "hot-reload/on_save", save_error);
                    m_last_error = current.error;
                    return false;
                }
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
            if (replacement->on_reload.IsValid()) {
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
            if (!m_initialized && m_world == nullptr) {
                return;
            }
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
            CloseLuaState();
            m_graphics_binding_context = {};
            m_heap_allocator.ClearQuotaExceeded();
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
        void CloseLuaState() noexcept
        {
            ResetApplicationCallbacks();
            for (auto& [key, instance] : m_instances) {
                (void)key;
                if (!instance) {
                    continue;
                }
                instance->environment.Reset();
                instance->on_start.Reset();
                instance->on_tick.Reset();
                instance->on_update.Reset();
                instance->on_destroy.Reset();
                instance->on_save.Reset();
                instance->on_reload.Reset();
                instance->on_collision.Reset();
            }
            if (m_lua) {
                lua_close(m_lua);
                m_lua = nullptr;
            }
        }

        bool ExecuteTextChunk(
            std::string_view source, std::string_view chunk_name,
            const Detail::LuaRef* environment, std::string& error)
        {
            m_heap_allocator.ClearQuotaExceeded();
            if (!Detail::LoadTextBuffer(m_lua, source, chunk_name, error)) {
                if (m_heap_allocator.WasQuotaExceeded()) {
                    error = QuotaExceededMessage(error);
                }
                m_heap_allocator.ClearQuotaExceeded();
                return false;
            }
            if (environment && environment->IsValid()) {
                environment->Push(m_lua);
                if (!Detail::SetChunkEnvironment(m_lua, -2, -1)) {
                    lua_pop(m_lua, 2);
                    error = "Could not apply Lua chunk environment.";
                    m_heap_allocator.ClearQuotaExceeded();
                    return false;
                }
                lua_pop(m_lua, 1);
            }
            InstructionsRemaining = MaximumInstructionsPerCall;
            lua_sethook(
                m_lua, &InstructionBudgetHook, LUA_MASKCOUNT,
                InstructionHookGranularity);
            const int status = lua_pcall(m_lua, 0, 0, 0);
            lua_sethook(m_lua, nullptr, 0, 0);
            InstructionsRemaining = 0;
            if (status != LUA_OK) {
                error = Detail::PopErrorString(m_lua);
                if (m_heap_allocator.WasQuotaExceeded()) {
                    error = QuotaExceededMessage(error);
                }
                m_heap_allocator.ClearQuotaExceeded();
                return false;
            }
            m_heap_allocator.ClearQuotaExceeded();
            return true;
        }

        bool CallWithBudget(int arg_count, int result_count, std::string& error)
        {
            m_heap_allocator.ClearQuotaExceeded();
            InstructionsRemaining = MaximumInstructionsPerCall;
            lua_sethook(
                m_lua, &InstructionBudgetHook, LUA_MASKCOUNT,
                InstructionHookGranularity);
            const int status = lua_pcall(m_lua, arg_count, result_count, 0);
            lua_sethook(m_lua, nullptr, 0, 0);
            InstructionsRemaining = 0;
            if (status != LUA_OK) {
                error = Detail::PopErrorString(m_lua);
                if (m_heap_allocator.WasQuotaExceeded()) {
                    error = QuotaExceededMessage(error);
                }
                m_heap_allocator.ClearQuotaExceeded();
                return false;
            }
            m_heap_allocator.ClearQuotaExceeded();
            return true;
        }

        bool CaptureApplicationCallback(
            const char* name, Detail::LuaRef& function)
        {
            if (m_dsl_runtime) {
                m_application_environment.Push(m_lua);
                lua_getfield(m_lua, -1, name);
                lua_remove(m_lua, -2);
            } else {
                lua_getglobal(m_lua, name);
            }
            if (lua_isnil(m_lua, -1)) {
                lua_pop(m_lua, 1);
                function.Reset();
                return true;
            }
            if (!lua_isfunction(m_lua, -1)) {
                lua_pop(m_lua, 1);
                m_last_error = std::string{"Lua application callback '"} +
                    name + "' must be a function.";
                return false;
            }
            function = Detail::LuaRef::FromStackPop(m_lua);
            return true;
        }

        bool InvokeApplicationCallback(
            Detail::LuaRef& function, std::string_view callback_name)
        {
            if (!function.IsValid()) {
                m_last_error.clear();
                return true;
            }
            function.Push(m_lua);
            std::string error;
            if (!CallWithBudget(0, 0, error)) {
                m_last_error = "Lua application callback '" +
                    std::string{callback_name} + "': " + error;
                return false;
            }
            m_last_error.clear();
            return true;
        }

        bool InvokeApplicationCallback(
            Detail::LuaRef& function, std::string_view callback_name,
            float delta_seconds)
        {
            if (!function.IsValid()) {
                m_last_error.clear();
                return true;
            }
            function.Push(m_lua);
            lua_pushnumber(m_lua, static_cast<lua_Number>(delta_seconds));
            std::string error;
            if (!CallWithBudget(1, 0, error)) {
                m_last_error = "Lua application callback '" +
                    std::string{callback_name} + "': " + error;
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
            m_application_init.Reset();
            m_application_update.Reset();
            m_application_draw.Reset();
            m_application_quit.Reset();
            m_application_loaded = false;
            m_application_started = false;
            m_application_environment.Reset();
        }

        bool CallSave(
            Detail::LuaRef& function, ECS::Entity entity,
            Detail::LuaRef& out_state, std::string& error)
        {
            function.Push(m_lua);
            Detail::PushEntity(m_lua, entity);
            if (!CallWithBudget(1, 1, error)) {
                return false;
            }
            out_state = Detail::LuaRef::FromStackPop(m_lua);
            return true;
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

        int PushResolvedModule(lua_State* state, const std::string& name)
        {
            if (!m_world) {
                return Detail::PushNilErrorTuple(
                    state, "Stratium modules require an active World.");
            }
            if (name == "stratium") {
                PushStratiumModule(state);
                lua_pushliteral(state, "");
                return 2;
            }
            if (name == "stratium.entity") {
                PushEntityModule(state);
                lua_pushliteral(state, "");
                return 2;
            }
            if (name == "stratium.transform") {
                PushTransformModule(state);
                lua_pushliteral(state, "");
                return 2;
            }
            if (name == "stratium.math") {
                PushMathModule(state);
                lua_pushliteral(state, "");
                return 2;
            }
            if (name == "stratium.core") {
                PushCoreModule(state);
                lua_pushliteral(state, "");
                return 2;
            }
            if (name == "stratium.ecs") {
                PushECSModule(state);
                lua_pushliteral(state, "");
                return 2;
            }
            if (name == "stratium.input") {
                PushInputModule(state);
                lua_pushliteral(state, "");
                return 2;
            }
            if (name == "stratium.audio") {
                PushAudioModule(state);
                lua_pushliteral(state, "");
                return 2;
            }
            if (name == "stratium.physics") {
                PushPhysicsModule(state);
                lua_pushliteral(state, "");
                return 2;
            }
            if (name == "stratium.assets") {
                PushAssetsModule(state);
                lua_pushliteral(state, "");
                return 2;
            }
            if (name == "stratium.graphics") {
                PushGraphicsModule(state);
                lua_pushliteral(state, "");
                return 2;
            }
            if (name == "stratium.scene") {
                PushSceneModule(state);
                lua_pushliteral(state, "");
                return 2;
            }
            if (name == "stratium.runtime") {
                PushRuntimeModule(state);
                lua_pushliteral(state, "");
                return 2;
            }
            return Detail::PushNilErrorTuple(
                state, "Lua module is not allowlisted: " + name);
        }

        bool PushDslApi()
        {
            lua_newtable(m_lua);
            const int api_index = lua_gettop(m_lua);
            const auto add_group = [this, api_index](
                const char* group_name,
                std::initializer_list<const char*> capabilities) {
                const int source_index = lua_gettop(m_lua);
                lua_newtable(m_lua);
                const int group_index = lua_gettop(m_lua);
                for (const char* capability : capabilities) {
                    lua_getfield(m_lua, source_index, capability);
                    if (!lua_isfunction(m_lua, -1)) {
                        lua_pop(m_lua, 3);
                        m_last_error = "DSL Engine capability is unavailable: " +
                            std::string{group_name} + "." + capability;
                        return false;
                    }
                    lua_setfield(m_lua, group_index, capability);
                }
                lua_setfield(m_lua, api_index, group_name);
                lua_pop(m_lua, 1);
                return true;
            };

            PushRuntimeModule(m_lua);
            if (!add_group("runtime", {"quit"})) {
                lua_pop(m_lua, 1);
                return false;
            }
            PushMathModule(m_lua);
            if (!add_group("math", {"vec2", "vec3", "vec4", "quat", "length"})) {
                lua_pop(m_lua, 1);
                return false;
            }
            PushEntityModule(m_lua);
            if (!add_group("entity", {"create", "destroy", "is_alive"})) {
                lua_pop(m_lua, 1);
                return false;
            }
            PushInputModule(m_lua);
            if (!add_group("input", {"is_key_down", "was_key_pressed"})) {
                lua_pop(m_lua, 1);
                return false;
            }
            PushTransformModule(m_lua);
            if (!add_group(
                    "transform", {"get_position", "set_position", "translate"})) {
                lua_pop(m_lua, 1);
                return false;
            }
            return true;
        }

        void PushEntityModule(lua_State* state)
        {
            Detail::PushEntityModule(state, m_world);
            const int module_index = lua_gettop(state);
            Detail::SetTableFunction(
                state, module_index, "destroy", [this](lua_State* inner) {
                    lua_pushboolean(
                        inner,
                        DestroyEntityFromScript(Detail::CheckEntity(inner, 1))
                            ? 1
                            : 0);
                    return 1;
                });
        }

        void PushSceneModule(lua_State* state)
        {
            Detail::PushSceneModule(state, m_world);
        }

        void PushCoreModule(lua_State* state)
        {
            Detail::PushCoreModule(state, m_world, &m_scripts_running);
        }

        void PushECSModule(lua_State* state)
        {
            Detail::PushECSModule(state, m_world);
        }

        void PushTransformModule(lua_State* state)
        {
            Detail::PushTransformModule(state, m_world);
        }

        void PushMathModule(lua_State* state)
        {
            Detail::PushMathModule(state);
        }

        void PushRuntimeModule(lua_State* state)
        {
            Detail::PushRuntimeModule(state, m_services.request_quit);
        }

        void PushInputModule(lua_State* state)
        {
            Detail::PushInputModule(state, m_services.input);
        }

        void PushAudioModule(lua_State* state)
        {
            Detail::PushAudioModule(
                state, m_services.audio,
                [this](const std::string& asset_id, std::string& error) {
                    return LoadAudioSound(asset_id, error);
                },
                [this](const std::string& asset_id) {
                    const auto found = m_audio_sounds.find(asset_id);
                    return found == m_audio_sounds.end()
                        ? Audio::SoundHandle{}
                        : found->second;
                });
        }

        void PushPhysicsModule(lua_State* state)
        {
            Detail::PushPhysicsModule(
                state, m_world, m_services.physics, m_services.physics_2d,
                [this](Physics::BodyHandle handle) {
                    return FindEntity(handle);
                },
                [this](Physics::Body2DHandle handle) {
                    return FindEntity(handle);
                });
        }

        void PushAssetsModule(lua_State* state)
        {
            Detail::ProjectAssetResolver resolve_asset =
                [this](
                    const std::string& asset_id,
                    std::initializer_list<std::string_view> extensions,
                    std::uintmax_t maximum_bytes,
                    std::filesystem::path& path, std::string& relative_path,
                    std::string& error) {
                    return ResolveProjectAsset(
                        asset_id, extensions, maximum_bytes, path,
                        relative_path, error);
                };
            Detail::PushAssetsModule(
                state, m_services.assets, std::move(resolve_asset),
                m_model_resources, m_next_model_resource_id);
        }

        void PushGraphicsModule(lua_State* state)
        {
            auto& context = m_graphics_binding_context;
            context = {};
            context.world = m_world;
            context.assets = m_services.assets;
            context.renderer = m_services.graphics;
            context.model_resources = &m_model_resources;
            context.model_instances = &m_model_instances;
            context.script_textures = &m_script_textures;
            context.resolve_project_asset =
                [this](
                    const std::string& asset_id,
                    std::initializer_list<std::string_view> extensions,
                    std::uintmax_t maximum_bytes,
                    std::filesystem::path& path, std::string& relative_path,
                    std::string& error) {
                    return ResolveProjectAsset(
                        asset_id, extensions, maximum_bytes, path,
                        relative_path, error);
                };
            context.ensure_script_quad = [this](
                Graphics::MeshHandle& mesh, std::string& error) {
                return EnsureScriptQuad(mesh, error);
            };
            context.create_model_instance = [this](
                ECS::Entity root, std::uint64_t resource_id,
                std::string& error) {
                return CreateModelInstance(root, resource_id, error);
            };
            Detail::PushGraphicsModule(state, context);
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

        void PushStratiumModule(lua_State* state)
        {
            lua_newtable(state);
            const int module_index = lua_gettop(state);
            PushCoreModule(state);
            lua_setfield(state, module_index, "Core");
            PushECSModule(state);
            lua_setfield(state, module_index, "ECS");
            PushEntityModule(state);
            lua_setfield(state, module_index, "Entity");
            PushTransformModule(state);
            lua_setfield(state, module_index, "Transform");
            PushMathModule(state);
            lua_setfield(state, module_index, "Math");
            PushInputModule(state);
            lua_setfield(state, module_index, "Input");
            PushAudioModule(state);
            lua_setfield(state, module_index, "Audio");
            PushPhysicsModule(state);
            lua_setfield(state, module_index, "Physics");
            PushAssetsModule(state);
            lua_setfield(state, module_index, "Assets");
            PushGraphicsModule(state);
            lua_setfield(state, module_index, "Graphics");
            PushSceneModule(state);
            lua_setfield(state, module_index, "Scene");
            PushRuntimeModule(state);
            lua_setfield(state, module_index, "Runtime");
        }

        bool GetCallback(
            Detail::LuaRef& environment, const char* name,
            Detail::LuaRef& function, std::string& error)
        {
            environment.Push(m_lua);
            lua_getfield(m_lua, -1, name);
            lua_remove(m_lua, -2);
            if (lua_isnil(m_lua, -1)) {
                lua_pop(m_lua, 1);
                function.Reset();
                return true;
            }
            if (!lua_isfunction(m_lua, -1)) {
                lua_pop(m_lua, 1);
                error = std::string{"Lua callback '"} + name +
                        "' must be a function.";
                return false;
            }
            function = Detail::LuaRef::FromStackPop(m_lua);
            return true;
        }

        bool Invoke(
            Detail::LuaRef& function, ECS::Entity entity,
            std::string_view asset_id, float delta_seconds,
            std::string_view callback, std::string& error)
        {
            if (!function.IsValid()) {
                return true;
            }
            function.Push(m_lua);
            Detail::PushEntity(m_lua, entity);
            lua_pushnumber(m_lua, static_cast<lua_Number>(delta_seconds));
            std::string call_error;
            if (!CallWithBudget(2, 0, call_error)) {
                error = ContextualError(asset_id, entity, callback, call_error);
                return false;
            }
            return true;
        }

        bool InvokeReload(
            Detail::LuaRef& function, ECS::Entity entity,
            std::string_view asset_id, const Detail::LuaRef& state,
            std::string_view callback, std::string& error)
        {
            function.Push(m_lua);
            Detail::PushEntity(m_lua, entity);
            state.Push(m_lua);
            std::string call_error;
            if (!CallWithBudget(2, 0, call_error)) {
                error = ContextualError(asset_id, entity, callback, call_error);
                return false;
            }
            return true;
        }

        bool InvokeCollision(
            Detail::LuaRef& function, ECS::Entity entity,
            std::string_view asset_id, const Detail::LuaRef& event,
            std::string_view callback, std::string& error)
        {
            if (!function.IsValid()) {
                return true;
            }
            function.Push(m_lua);
            Detail::PushEntity(m_lua, entity);
            event.Push(m_lua);
            std::string call_error;
            if (!CallWithBudget(2, 0, call_error)) {
                error = ContextualError(asset_id, entity, callback, call_error);
                return false;
            }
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
                    !found->second->on_collision.IsValid()) {
                    continue;
                }
                auto& instance = *found->second;
                lua_newtable(m_lua);
                const int event_index = lua_gettop(m_lua);
                Detail::SetTableField(
                    m_lua, event_index, "type",
                    invocation.began ? "begin" : "end");
                Detail::SetTableField(
                    m_lua, event_index, "dimension",
                    invocation.is_2d ? "2d" : "3d");
                if (invocation.other) {
                    Detail::SetTableField(
                        m_lua, event_index, "other", invocation.other);
                }
                Detail::LuaRef event = Detail::LuaRef::FromStackPop(m_lua);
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

            lua_newtable(m_lua);
            const int env_index = lua_gettop(m_lua);
            lua_newtable(m_lua);
            lua_getglobal(m_lua, "_G");
            lua_setfield(m_lua, -2, "__index");
            lua_setmetatable(m_lua, env_index);

            lua_pushvalue(m_lua, env_index);
            lua_setfield(m_lua, env_index, "_G");
            lua_getglobal(m_lua, "require");
            lua_setfield(m_lua, env_index, "require");
            for (const char* library : {"math", "string", "table"}) {
                CopyLibraryIntoEnvironment(m_lua, env_index, library);
            }
            instance.environment = Detail::LuaRef::FromStackPop(m_lua);

            const std::string chunk_name = "@" + instance.path.string();
            if (!ExecuteTextChunk(
                    source, chunk_name, &instance.environment, m_last_error)) {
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
                    if (retired_instance->on_destroy.IsValid()) {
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
        Detail::GraphicsBindingContext m_graphics_binding_context;
        lua_State* m_lua = nullptr;
        World* m_world = nullptr;
        ScriptServices m_services;
        std::filesystem::path m_asset_root;
        std::unordered_map<std::string, Audio::SoundHandle> m_audio_sounds;
        std::unordered_map<std::string, Graphics::TextureHandle> m_script_textures;
        ModelResourceMap m_model_resources;
        ModelInstanceMap m_model_instances;
        Graphics::MeshHandle m_script_quad_mesh;
        std::unordered_map<std::uint64_t, std::unique_ptr<RuntimeInstance>>
            m_instances;
        std::unordered_set<std::uint64_t> m_destroying_entities;
        std::unordered_set<std::uint64_t> m_invoking_entities;
        std::unordered_set<std::uint64_t> m_pending_destroy_entities;
        ECS::DeferredCommands m_deferred_commands;
        std::chrono::steady_clock::time_point m_last_reload_poll{};
        std::uint64_t m_next_model_resource_id = 1;
        Detail::LuaRef m_application_init;
        Detail::LuaRef m_application_update;
        Detail::LuaRef m_application_draw;
        Detail::LuaRef m_application_quit;
        bool m_initialized = false;
        bool m_scripts_running = false;
        bool m_application_loaded = false;
        bool m_application_started = false;
        std::string m_last_error;
        std::string m_last_script_error;
        Detail::LuaRef m_application_environment;
        bool m_dsl_runtime = false;
    };

    ScriptEngine::ScriptEngine() : m_impl(std::make_unique<Impl>()) {}

    bool ScriptEngine::SupportsDslRuntime() noexcept
    {
#if defined(STRATIUM_SCRIPTING_LUAJIT)
        return true;
#else
        return false;
#endif
    }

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

    bool ScriptEngine::LoadApplicationSource(
        std::string_view source, std::string_view chunk_name)
    {
        return m_impl && m_impl->LoadApplicationSource(source, chunk_name);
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
