#include "StratiumEngine/Scripting/DubsarRuntime.hpp"

#include "DubsarCAbi.hpp"
#include "LuaHeapAllocator.hpp"

#if defined(STRATIUM_SCRIPTING_LUAJIT)
extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <luajit.h>
#include <lualib.h>
}
#endif

#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace Stratium::Scripting {

#if defined(STRATIUM_SCRIPTING_LUAJIT)
    namespace {

        constexpr std::size_t DubsarHeapQuotaBytes = 64u * 1024u * 1024u;
        constexpr int InstructionHookGranularity = 1000;
        constexpr std::uint64_t MaximumInstructionsPerCall = 200'000;

        thread_local std::uint64_t DubsarInstructionsRemaining = 0;

        void DubsarInstructionBudgetHook(lua_State* state, lua_Debug*)
        {
            if (DubsarInstructionsRemaining <=
                static_cast<std::uint64_t>(InstructionHookGranularity)) {
                lua_pushliteral(state, "Dubsar instruction budget exceeded.");
                lua_error(state);
                return;
            }
            DubsarInstructionsRemaining -=
                static_cast<std::uint64_t>(InstructionHookGranularity);
        }

        constexpr char DubsarBootstrapSource[] = R"lua(
local ffi, abi_ptr = ...

ffi.cdef[[
typedef struct stratium_dubsar_context stratium_dubsar_context;

typedef struct stratium_dubsar_entity {
    uint32_t index;
    uint32_t generation;
} stratium_dubsar_entity;

typedef struct stratium_dubsar_vec2 {
    float x;
    float y;
} stratium_dubsar_vec2;

typedef struct stratium_dubsar_vec3 {
    float x;
    float y;
    float z;
} stratium_dubsar_vec3;

typedef struct stratium_dubsar_vec4 {
    float x;
    float y;
    float z;
    float w;
} stratium_dubsar_vec4;

typedef struct stratium_dubsar_quat {
    float w;
    float x;
    float y;
    float z;
} stratium_dubsar_quat;

typedef enum stratium_dubsar_status {
    STRATIUM_DUBSAR_OK = 0,
    STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT = 1,
    STRATIUM_DUBSAR_ERR_UNAVAILABLE = 2,
    STRATIUM_DUBSAR_ERR_NUMERIC = 3,
    STRATIUM_DUBSAR_ERR_INTERNAL = 4
} stratium_dubsar_status;

typedef struct stratium_dubsar_abi {
    stratium_dubsar_context* context;
    void (*last_error)(const stratium_dubsar_context* ctx, const char** out_ptr, uint32_t* out_len);
    stratium_dubsar_status (*runtime_quit)(stratium_dubsar_context* ctx);
    stratium_dubsar_status (*math_vec2)(stratium_dubsar_context* ctx, float x, float y, stratium_dubsar_vec2* out_value);
    stratium_dubsar_status (*math_vec3)(stratium_dubsar_context* ctx, float x, float y, float z, stratium_dubsar_vec3* out_value);
    stratium_dubsar_status (*math_vec4)(stratium_dubsar_context* ctx, float x, float y, float z, float w, stratium_dubsar_vec4* out_value);
    stratium_dubsar_status (*math_quat)(stratium_dubsar_context* ctx, float w, float x, float y, float z, stratium_dubsar_quat* out_value);
    stratium_dubsar_status (*math_length_vec2)(stratium_dubsar_context* ctx, stratium_dubsar_vec2 value, float* out_length);
    stratium_dubsar_status (*math_length_vec3)(stratium_dubsar_context* ctx, stratium_dubsar_vec3 value, float* out_length);
    stratium_dubsar_status (*math_length_vec4)(stratium_dubsar_context* ctx, stratium_dubsar_vec4 value, float* out_length);
    stratium_dubsar_status (*entity_create)(stratium_dubsar_context* ctx, const char* name_ptr, uint32_t name_len, stratium_dubsar_entity* out_entity);
    stratium_dubsar_status (*entity_destroy)(stratium_dubsar_context* ctx, stratium_dubsar_entity entity, uint8_t* out_destroyed);
    stratium_dubsar_status (*entity_is_alive)(stratium_dubsar_context* ctx, stratium_dubsar_entity entity, uint8_t* out_alive);
    stratium_dubsar_status (*input_is_key_down)(stratium_dubsar_context* ctx, const char* name_ptr, uint32_t name_len, uint8_t* out_down);
    stratium_dubsar_status (*input_was_key_pressed)(stratium_dubsar_context* ctx, const char* name_ptr, uint32_t name_len, uint8_t* out_pressed);
    stratium_dubsar_status (*transform_get_position)(stratium_dubsar_context* ctx, stratium_dubsar_entity entity, stratium_dubsar_vec3* out_position, uint8_t* out_found);
    stratium_dubsar_status (*transform_set_position)(stratium_dubsar_context* ctx, stratium_dubsar_entity entity, stratium_dubsar_vec3 position, uint8_t* out_ok);
    stratium_dubsar_status (*transform_translate)(stratium_dubsar_context* ctx, stratium_dubsar_entity entity, stratium_dubsar_vec3 offset, uint8_t* out_ok);
    stratium_dubsar_status (*numeric_cast)(stratium_dubsar_context* ctx, uint32_t type_code, double value, double* out_result);
    stratium_dubsar_status (*numeric_integer_op)(stratium_dubsar_context* ctx, uint32_t type_code, uint32_t op_code, double left, double right, double* out_result);
    stratium_dubsar_status (*numeric_float_op)(stratium_dubsar_context* ctx, uint32_t type_code, uint32_t op_code, double left, double right, double* out_result);
    stratium_dubsar_status (*numeric_negate)(stratium_dubsar_context* ctx, uint32_t type_code, double value, double* out_result);
} stratium_dubsar_abi;
]]

local abi = ffi.cast("const stratium_dubsar_abi*", abi_ptr)
local ctx = abi.context
local istype = ffi.istype
local ffi_string = ffi.string
local lua_error = error
local lua_type = type

local entity_t = ffi.typeof("stratium_dubsar_entity")
local vec2_t = ffi.typeof("stratium_dubsar_vec2")
local vec3_t = ffi.typeof("stratium_dubsar_vec3")
local vec4_t = ffi.typeof("stratium_dubsar_vec4")
local quat_t = ffi.typeof("stratium_dubsar_quat")

local err_ptr = ffi.new("const char*[1]")
local err_len = ffi.new("uint32_t[1]")
local out_entity = ffi.new("stratium_dubsar_entity[1]")
local out_vec2 = ffi.new("stratium_dubsar_vec2[1]")
local out_vec3 = ffi.new("stratium_dubsar_vec3[1]")
local out_vec4 = ffi.new("stratium_dubsar_vec4[1]")
local out_quat = ffi.new("stratium_dubsar_quat[1]")
local out_float = ffi.new("float[1]")
local out_double = ffi.new("double[1]")
local out_u8 = ffi.new("uint8_t[1]")

local function raise_abi_error(fallback)
    abi.last_error(ctx, err_ptr, err_len)
    if err_len[0] > 0 then
        lua_error(ffi_string(err_ptr[0], err_len[0]), 3)
    else
        lua_error(fallback, 3)
    end
end

local function check_status(status, fallback)
    if status ~= 0 then
        raise_abi_error(fallback)
    end
end

local function require_string(value, name)
    if lua_type(value) ~= "string" then
        lua_error(name .. " must be a string.", 3)
    end
    return value
end

local type_codes = {
    i32 = 1,
    u32 = 2,
    f32 = 3,
    f64 = 4
}

local op_codes = {
    ["+"] = 1,
    ["-"] = 2,
    ["*"] = 3,
    ["/"] = 4,
    ["%"] = 5
}

local api = {
    runtime = {
        quit = function()
            local status = abi.runtime_quit(ctx)
            check_status(status, "runtime.quit failed.")
        end
    },
    math = {
        vec2 = function(x, y)
            check_status(abi.math_vec2(ctx, x, y, out_vec2), "math.vec2 failed.")
            return vec2_t(out_vec2[0].x, out_vec2[0].y)
        end,
        vec3 = function(x, y, z)
            check_status(abi.math_vec3(ctx, x, y, z, out_vec3), "math.vec3 failed.")
            return vec3_t(out_vec3[0].x, out_vec3[0].y, out_vec3[0].z)
        end,
        vec4 = function(x, y, z, w)
            check_status(abi.math_vec4(ctx, x, y, z, w, out_vec4), "math.vec4 failed.")
            return vec4_t(out_vec4[0].x, out_vec4[0].y, out_vec4[0].z, out_vec4[0].w)
        end,
        quat = function(w, x, y, z)
            check_status(abi.math_quat(ctx, w, x, y, z, out_quat), "math.quat failed.")
            return quat_t(out_quat[0].w, out_quat[0].x, out_quat[0].y, out_quat[0].z)
        end,
        length = function(value)
            if istype(vec2_t, value) then
                check_status(abi.math_length_vec2(ctx, value, out_float), "math.length failed.")
                return out_float[0]
            elseif istype(vec3_t, value) then
                check_status(abi.math_length_vec3(ctx, value, out_float), "math.length failed.")
                return out_float[0]
            elseif istype(vec4_t, value) then
                check_status(abi.math_length_vec4(ctx, value, out_float), "math.length failed.")
                return out_float[0]
            end
            lua_error("math.length requires a Vec2, Vec3, or Vec4 value.", 2)
        end
    },
    entity = {
        create = function(name)
            local text = require_string(name, "entity.create name")
            check_status(abi.entity_create(ctx, text, #text, out_entity), "entity.create failed.")
            return entity_t(out_entity[0].index, out_entity[0].generation)
        end,
        destroy = function(entity)
            if not istype(entity_t, entity) then
                lua_error("entity.destroy requires an Entity value.", 2)
            end
            check_status(abi.entity_destroy(ctx, entity, out_u8), "entity.destroy failed.")
            return out_u8[0] ~= 0
        end,
        is_alive = function(entity)
            if not istype(entity_t, entity) then
                lua_error("entity.is_alive requires an Entity value.", 2)
            end
            check_status(abi.entity_is_alive(ctx, entity, out_u8), "entity.is_alive failed.")
            return out_u8[0] ~= 0
        end
    },
    input = {
        is_key_down = function(name)
            local text = require_string(name, "input.is_key_down name")
            check_status(abi.input_is_key_down(ctx, text, #text, out_u8), "input.is_key_down failed.")
            return out_u8[0] ~= 0
        end,
        was_key_pressed = function(name)
            local text = require_string(name, "input.was_key_pressed name")
            check_status(abi.input_was_key_pressed(ctx, text, #text, out_u8), "input.was_key_pressed failed.")
            return out_u8[0] ~= 0
        end
    },
    transform = {
        get_position = function(entity)
            if not istype(entity_t, entity) then
                lua_error("transform.get_position requires an Entity value.", 2)
            end
            check_status(
                abi.transform_get_position(ctx, entity, out_vec3, out_u8),
                "transform.get_position failed.")
            if out_u8[0] == 0 then
                return nil
            end
            return vec3_t(out_vec3[0].x, out_vec3[0].y, out_vec3[0].z)
        end,
        set_position = function(entity, position)
            if not istype(entity_t, entity) or not istype(vec3_t, position) then
                lua_error("transform.set_position requires (Entity, Vec3).", 2)
            end
            check_status(
                abi.transform_set_position(ctx, entity, position, out_u8),
                "transform.set_position failed.")
            return out_u8[0] ~= 0
        end,
        translate = function(entity, offset)
            if not istype(entity_t, entity) or not istype(vec3_t, offset) then
                lua_error("transform.translate requires (Entity, Vec3).", 2)
            end
            check_status(
                abi.transform_translate(ctx, entity, offset, out_u8),
                "transform.translate failed.")
            return out_u8[0] ~= 0
        end
    }
}

return {
    __stratium_dsl_api = api,
    __stratium_dsl_cast = function(type_name, value)
        local code = type_codes[type_name] or 0
        check_status(abi.numeric_cast(ctx, code, value, out_double), "DSL cast failed.")
        return out_double[0]
    end,
    __stratium_dsl_integer = function(type_name, op_name, left, right)
        local type_code = type_codes[type_name] or 0
        local op_code = op_codes[op_name] or 0
        check_status(
            abi.numeric_integer_op(ctx, type_code, op_code, left, right, out_double),
            "DSL integer operation failed.")
        return out_double[0]
    end,
    __stratium_dsl_float = function(type_name, op_name, left, right)
        local type_code = type_codes[type_name] or 0
        local op_code = op_codes[op_name] or 0
        check_status(
            abi.numeric_float_op(ctx, type_code, op_code, left, right, out_double),
            "DSL float operation failed.")
        return out_double[0]
    end,
    __stratium_dsl_negate = function(type_name, value)
        local code = type_codes[type_name] or 0
        check_status(abi.numeric_negate(ctx, code, value, out_double), "DSL negation failed.")
        return out_double[0]
    end
}
)lua";

        void ClearGlobal(lua_State* state, const char* name)
        {
            lua_pushnil(state);
            lua_setglobal(state, name);
        }

        std::string PopErrorMessage(lua_State* state)
        {
            size_t len = 0;
            const char* message = lua_tolstring(state, -1, &len);
            std::string result = (message && len > 0)
                ? std::string(message, len)
                : std::string{"Unknown LuaJIT error."};
            lua_pop(state, 1);
            return result;
        }

    } // namespace
#endif

    class DubsarRuntime::Impl
    {
    public:
        ~Impl()
        {
            Shutdown();
        }

        bool Initialize(
            World& world,
            const DubsarServices& services,
            const DubsarConfig& config)
        {
            if (m_initialized) {
                m_last_error = "Dubsar runtime is already initialized.";
                return false;
            }
#if !defined(STRATIUM_SCRIPTING_LUAJIT)
            static_cast<void>(world);
            static_cast<void>(services);
            static_cast<void>(config);
            m_last_error =
                "Dubsar runtime requires the LuaJIT 2.1 backend; "
                "PUC Lua is not supported.";
            return false;
#else
            m_context.world = &world;
            m_context.input = services.input;
            m_context.request_quit = services.request_quit;
            m_context.last_error.clear();
            m_abi = Detail::MakeDubsarAbi(&m_context);

            m_state = lua_newstate(
                &Detail::LuaHeapAllocator::Reallocate,
                &m_heap_allocator);
            if (!m_state) {
                m_last_error = "Could not create LuaJIT VM for Dubsar runtime.";
                return false;
            }

            if (config.disable_luajit_jit &&
                luaJIT_setmode(
                    m_state, 0,
                    LUAJIT_MODE_ENGINE | LUAJIT_MODE_OFF) == 0) {
                Shutdown();
                m_last_error =
                    "LuaJIT could not switch to interpreter-only mode.";
                return false;
            }

            lua_pushcfunction(m_state, luaopen_base);
            lua_pushliteral(m_state, "");
            if (lua_pcall(m_state, 1, 0, 0) != 0) {
                const auto error = PopErrorMessage(m_state);
                Shutdown();
                m_last_error = "Could not open Lua base library: " + error;
                return false;
            }

            ClearGlobal(m_state, "dofile");
            ClearGlobal(m_state, "loadfile");
            ClearGlobal(m_state, "load");
            ClearGlobal(m_state, "loadstring");
            ClearGlobal(m_state, "getfenv");
            ClearGlobal(m_state, "setfenv");
            ClearGlobal(m_state, "collectgarbage");
            ClearGlobal(m_state, "require");
            ClearGlobal(m_state, "package");
            ClearGlobal(m_state, "io");
            ClearGlobal(m_state, "os");
            ClearGlobal(m_state, "debug");
            ClearGlobal(m_state, "jit");
            ClearGlobal(m_state, "ffi");

            const int bootstrap_load = luaL_loadbufferx(
                m_state,
                DubsarBootstrapSource,
                sizeof(DubsarBootstrapSource) - 1,
                "=[dubsar-ffi-bootstrap]",
                "t");
            if (bootstrap_load != 0) {
                const auto error = PopErrorMessage(m_state);
                Shutdown();
                m_last_error = "Could not load Dubsar FFI bootstrap: " + error;
                return false;
            }

            lua_pushcfunction(m_state, luaopen_ffi);
            lua_pushliteral(m_state, "ffi");
            if (lua_pcall(m_state, 1, 1, 0) != 0) {
                const auto error = PopErrorMessage(m_state);
                Shutdown();
                m_last_error = "Could not open LuaJIT FFI for bootstrap: " + error;
                return false;
            }
            // Ensure ffi is never left as a global even if luaopen_ffi registered it.
            ClearGlobal(m_state, "ffi");

            lua_pushlightuserdata(m_state, &m_abi);
            if (lua_pcall(m_state, 2, 1, 0) != 0) {
                const auto error = PopErrorMessage(m_state);
                Shutdown();
                m_last_error = "Dubsar FFI bootstrap failed: " + error;
                return false;
            }
            if (!lua_istable(m_state, -1)) {
                lua_pop(m_state, 1);
                Shutdown();
                m_last_error =
                    "Dubsar FFI bootstrap did not return an environment table.";
                return false;
            }
            m_env_ref = luaL_ref(m_state, LUA_REGISTRYINDEX);
            m_initialized = true;
            m_last_error.clear();
            return true;
#endif
        }

        bool LoadSource(
            std::string_view generated_lua_source,
            std::string_view chunk_name)
        {
#if !defined(STRATIUM_SCRIPTING_LUAJIT)
            static_cast<void>(generated_lua_source);
            static_cast<void>(chunk_name);
            m_last_error =
                "Dubsar runtime requires the LuaJIT 2.1 backend; "
                "PUC Lua is not supported.";
            return false;
#else
            if (!m_initialized || !m_state || m_env_ref == LUA_NOREF) {
                m_last_error = "Dubsar runtime is not initialized.";
                return false;
            }
            if (m_loaded) {
                m_last_error = "Dubsar application is already loaded.";
                return false;
            }
            if (!generated_lua_source.empty() &&
                generated_lua_source.front() == '\x1b') {
                m_last_error =
                    "Dubsar runtime rejects binary Lua bytecode chunks.";
                return false;
            }

            const std::string chunk(chunk_name);
            const int load_status = luaL_loadbufferx(
                m_state,
                generated_lua_source.data(),
                generated_lua_source.size(),
                chunk.c_str(),
                "t");
            if (load_status != 0) {
                m_last_error = PopErrorMessage(m_state);
                return false;
            }

            lua_rawgeti(m_state, LUA_REGISTRYINDEX, m_env_ref);
            if (!lua_setfenv(m_state, -2)) {
                lua_pop(m_state, 1);
                m_last_error = "Could not bind Dubsar sandbox environment.";
                return false;
            }

            if (!CallProtected(0, 0)) {
                ReleaseCallbackRefs();
                return false;
            }

            if (!CaptureCallback("init", m_init_ref) ||
                !CaptureCallback("update", m_update_ref) ||
                !CaptureCallback("draw", m_draw_ref) ||
                !CaptureCallback("quit", m_quit_ref)) {
                ReleaseCallbackRefs();
                return false;
            }

            m_loaded = true;
            m_last_error.clear();
            return true;
#endif
        }

        bool Start()
        {
#if !defined(STRATIUM_SCRIPTING_LUAJIT)
            m_last_error = "Dubsar runtime requires LuaJIT 2.1.";
            return false;
#else
            if (!m_initialized) {
                m_last_error = "Dubsar runtime is not initialized.";
                return false;
            }
            if (!m_loaded) {
                m_last_error = "Dubsar application must be loaded before starting.";
                return false;
            }
            if (m_started) {
                m_last_error = "Dubsar application is already started.";
                return false;
            }
            if (!InvokeCallback(m_init_ref, "init")) {
                return false;
            }
            m_started = true;
            m_last_error.clear();
            return true;
#endif
        }

        bool Update(float delta_seconds)
        {
#if !defined(STRATIUM_SCRIPTING_LUAJIT)
            static_cast<void>(delta_seconds);
            m_last_error = "Dubsar runtime requires LuaJIT 2.1.";
            return false;
#else
            if (!m_initialized || !m_started) {
                m_last_error = "Dubsar application is not started.";
                return false;
            }
            if (!std::isfinite(delta_seconds) || delta_seconds < 0.0f) {
                m_last_error =
                    "Dubsar update delta must be finite and non-negative.";
                return false;
            }
            if (m_update_ref == LUA_NOREF) {
                m_last_error.clear();
                return true;
            }
            lua_rawgeti(m_state, LUA_REGISTRYINDEX, m_update_ref);
            lua_pushnumber(m_state, static_cast<lua_Number>(delta_seconds));
            if (!CallProtected(1, 0)) {
                m_last_error = "Dubsar callback 'update': " + m_last_error;
                return false;
            }
            m_last_error.clear();
            return true;
#endif
        }

        bool Draw()
        {
#if !defined(STRATIUM_SCRIPTING_LUAJIT)
            m_last_error = "Dubsar runtime requires LuaJIT 2.1.";
            return false;
#else
            if (!m_initialized || !m_started) {
                m_last_error = "Dubsar application is not started.";
                return false;
            }
            return InvokeCallback(m_draw_ref, "draw");
#endif
        }

        bool Stop()
        {
#if !defined(STRATIUM_SCRIPTING_LUAJIT)
            m_last_error.clear();
            return true;
#else
            if (!m_initialized || !m_started) {
                m_started = false;
                m_last_error.clear();
                return true;
            }
            const bool succeeded = InvokeCallback(m_quit_ref, "quit");
            m_started = false;
            return succeeded;
#endif
        }

        void Shutdown()
        {
#if defined(STRATIUM_SCRIPTING_LUAJIT)
            if (m_state) {
                ReleaseCallbackRefs();
                if (m_env_ref != LUA_NOREF) {
                    luaL_unref(m_state, LUA_REGISTRYINDEX, m_env_ref);
                    m_env_ref = LUA_NOREF;
                }
                lua_close(m_state);
                m_state = nullptr;
            }
            m_context.world = nullptr;
            m_context.input = nullptr;
            m_context.request_quit = {};
            m_context.last_error.clear();
            m_abi = {};
#endif
            m_loaded = false;
            m_started = false;
            m_initialized = false;
        }

        bool IsInitialized() const noexcept { return m_initialized; }
        bool IsLoaded() const noexcept { return m_loaded; }
        bool IsStarted() const noexcept { return m_started; }
        const std::string& GetLastError() const noexcept { return m_last_error; }

    private:
#if defined(STRATIUM_SCRIPTING_LUAJIT)
        bool CallProtected(int arg_count, int result_count)
        {
            m_heap_allocator.ClearQuotaExceeded();
            DubsarInstructionsRemaining = MaximumInstructionsPerCall;
            lua_sethook(
                m_state, &DubsarInstructionBudgetHook, LUA_MASKCOUNT,
                InstructionHookGranularity);
            const int status = lua_pcall(m_state, arg_count, result_count, 0);
            lua_sethook(m_state, nullptr, 0, 0);
            DubsarInstructionsRemaining = 0;
            if (status != 0) {
                m_last_error = PopErrorMessage(m_state);
                if (m_heap_allocator.WasQuotaExceeded()) {
                    m_last_error = "Dubsar heap quota exceeded.";
                }
                m_heap_allocator.ClearQuotaExceeded();
                return false;
            }
            m_heap_allocator.ClearQuotaExceeded();
            return true;
        }

        bool CaptureCallback(const char* name, int& out_ref)
        {
            if (out_ref != LUA_NOREF) {
                luaL_unref(m_state, LUA_REGISTRYINDEX, out_ref);
                out_ref = LUA_NOREF;
            }
            lua_rawgeti(m_state, LUA_REGISTRYINDEX, m_env_ref);
            lua_getfield(m_state, -1, name);
            lua_remove(m_state, -2);
            if (lua_isnil(m_state, -1)) {
                lua_pop(m_state, 1);
                return true;
            }
            if (!lua_isfunction(m_state, -1)) {
                lua_pop(m_state, 1);
                m_last_error = std::string{"Dubsar callback '"} +
                    name + "' must be a function.";
                return false;
            }
            out_ref = luaL_ref(m_state, LUA_REGISTRYINDEX);
            return true;
        }

        bool InvokeCallback(int callback_ref, std::string_view callback_name)
        {
            if (callback_ref == LUA_NOREF) {
                m_last_error.clear();
                return true;
            }
            lua_rawgeti(m_state, LUA_REGISTRYINDEX, callback_ref);
            if (!CallProtected(0, 0)) {
                m_last_error = "Dubsar callback '" +
                    std::string{callback_name} + "': " + m_last_error;
                return false;
            }
            m_last_error.clear();
            return true;
        }

        void ReleaseCallbackRefs()
        {
            const auto unref = [this](int& ref) {
                if (ref != LUA_NOREF) {
                    luaL_unref(m_state, LUA_REGISTRYINDEX, ref);
                    ref = LUA_NOREF;
                }
            };
            unref(m_init_ref);
            unref(m_update_ref);
            unref(m_draw_ref);
            unref(m_quit_ref);
        }

        Detail::LuaHeapAllocator m_heap_allocator{DubsarHeapQuotaBytes};
        stratium_dubsar_context m_context;
        stratium_dubsar_abi m_abi{};
        lua_State* m_state = nullptr;
        int m_env_ref = LUA_NOREF;
        int m_init_ref = LUA_NOREF;
        int m_update_ref = LUA_NOREF;
        int m_draw_ref = LUA_NOREF;
        int m_quit_ref = LUA_NOREF;
#endif
        bool m_initialized = false;
        bool m_loaded = false;
        bool m_started = false;
        std::string m_last_error;
    };

    DubsarRuntime::DubsarRuntime() : m_impl(std::make_unique<Impl>()) {}
    DubsarRuntime::~DubsarRuntime() = default;
    DubsarRuntime::DubsarRuntime(DubsarRuntime&&) noexcept = default;
    DubsarRuntime& DubsarRuntime::operator=(DubsarRuntime&&) noexcept = default;

    bool DubsarRuntime::SupportsDubsarRuntime() noexcept
    {
#if defined(STRATIUM_SCRIPTING_LUAJIT)
        return true;
#else
        return false;
#endif
    }

    bool DubsarRuntime::Initialize(
        World& world,
        const DubsarServices& services,
        const DubsarConfig& config)
    {
        return m_impl->Initialize(world, services, config);
    }

    bool DubsarRuntime::LoadSource(
        std::string_view generated_lua_source,
        std::string_view chunk_name)
    {
        return m_impl->LoadSource(generated_lua_source, chunk_name);
    }

    bool DubsarRuntime::Start()
    {
        return m_impl->Start();
    }

    bool DubsarRuntime::Update(float delta_seconds)
    {
        return m_impl->Update(delta_seconds);
    }

    bool DubsarRuntime::Draw()
    {
        return m_impl->Draw();
    }

    bool DubsarRuntime::Stop()
    {
        return m_impl->Stop();
    }

    void DubsarRuntime::Shutdown()
    {
        m_impl->Shutdown();
    }

    bool DubsarRuntime::IsInitialized() const noexcept
    {
        return m_impl->IsInitialized();
    }

    bool DubsarRuntime::IsLoaded() const noexcept
    {
        return m_impl->IsLoaded();
    }

    bool DubsarRuntime::IsStarted() const noexcept
    {
        return m_impl->IsStarted();
    }

    const std::string& DubsarRuntime::GetLastError() const noexcept
    {
        return m_impl->GetLastError();
    }

} // namespace Stratium::Scripting
