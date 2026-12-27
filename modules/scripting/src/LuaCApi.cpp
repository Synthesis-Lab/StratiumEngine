#include "LuaCApi.hpp"

#include <cmath>
#include <cstring>
#include <limits>
#include <new>
#include <stdexcept>
#include <utility>

namespace Stratium::Scripting::Detail {
    namespace {

        constexpr const char* EntityMetatableName = "Stratium.Entity";
        constexpr const char* Vec2MetatableName = "Stratium.Vec2";
        constexpr const char* Vec3MetatableName = "Stratium.Vec3";
        constexpr const char* Vec4MetatableName = "Stratium.Vec4";
        constexpr const char* QuatMetatableName = "Stratium.Quat";
        constexpr const char* CallbackMetatableName = "Stratium.CppCallback";

        using CallbackType = std::function<int(lua_State*)>;

        int CallbackGc(lua_State* state) noexcept
        {
            auto* callback = static_cast<CallbackType*>(
                lua_touserdata(state, 1));
            if (callback) {
                callback->~CallbackType();
            }
            return 0;
        }

        int CallbackTrampoline(lua_State* state)
        {
            auto* callback = static_cast<CallbackType*>(
                lua_touserdata(state, lua_upvalueindex(1)));
            if (!callback || !(*callback)) {
                return luaL_error(state, "Invalid C++ callback.");
            }
            std::string error_message;
            try {
                return (*callback)(state);
            } catch (const std::exception& exception) {
                error_message = exception.what();
            } catch (...) {
                error_message = "Unhandled C++ exception in Lua callback.";
            }
            lua_pushlstring(state, error_message.data(), error_message.size());
            return lua_error(state);
        }

        int EntityIndex(lua_State* state)
        {
            const auto* entity = static_cast<const ECS::Entity*>(
                luaL_checkudata(state, 1, EntityMetatableName));
            const char* key = luaL_checkstring(state, 2);
            if (std::strcmp(key, "index") == 0) {
                lua_pushnumber(state, static_cast<lua_Number>(entity->index));
                return 1;
            }
            if (std::strcmp(key, "generation") == 0) {
                lua_pushnumber(
                    state, static_cast<lua_Number>(entity->generation));
                return 1;
            }
            lua_pushnil(state);
            return 1;
        }

        int EntityNewIndex(lua_State* state)
        {
            return luaL_error(state, "Entity fields are read-only.");
        }

        int EntityEqual(lua_State* state)
        {
            const auto* left = static_cast<const ECS::Entity*>(
                luaL_checkudata(state, 1, EntityMetatableName));
            const auto* right = static_cast<const ECS::Entity*>(
                luaL_checkudata(state, 2, EntityMetatableName));
            lua_pushboolean(state, (*left == *right) ? 1 : 0);
            return 1;
        }

        int Vec2Index(lua_State* state)
        {
            const auto* value = static_cast<const glm::vec2*>(
                luaL_checkudata(state, 1, Vec2MetatableName));
            const char* key = luaL_checkstring(state, 2);
            if (std::strcmp(key, "x") == 0) {
                lua_pushnumber(state, static_cast<lua_Number>(value->x));
                return 1;
            }
            if (std::strcmp(key, "y") == 0) {
                lua_pushnumber(state, static_cast<lua_Number>(value->y));
                return 1;
            }
            lua_pushnil(state);
            return 1;
        }

        int Vec2NewIndex(lua_State* state)
        {
            auto* value = static_cast<glm::vec2*>(
                luaL_checkudata(state, 1, Vec2MetatableName));
            const char* key = luaL_checkstring(state, 2);
            const float component = static_cast<float>(luaL_checknumber(state, 3));
            if (std::strcmp(key, "x") == 0) {
                value->x = component;
                return 0;
            }
            if (std::strcmp(key, "y") == 0) {
                value->y = component;
                return 0;
            }
            return luaL_error(state, "Unknown Vec2 field '%s'.", key);
        }

        int Vec3Index(lua_State* state)
        {
            const auto* value = static_cast<const glm::vec3*>(
                luaL_checkudata(state, 1, Vec3MetatableName));
            const char* key = luaL_checkstring(state, 2);
            if (std::strcmp(key, "x") == 0) {
                lua_pushnumber(state, static_cast<lua_Number>(value->x));
                return 1;
            }
            if (std::strcmp(key, "y") == 0) {
                lua_pushnumber(state, static_cast<lua_Number>(value->y));
                return 1;
            }
            if (std::strcmp(key, "z") == 0) {
                lua_pushnumber(state, static_cast<lua_Number>(value->z));
                return 1;
            }
            lua_pushnil(state);
            return 1;
        }

        int Vec3NewIndex(lua_State* state)
        {
            auto* value = static_cast<glm::vec3*>(
                luaL_checkudata(state, 1, Vec3MetatableName));
            const char* key = luaL_checkstring(state, 2);
            const float component = static_cast<float>(luaL_checknumber(state, 3));
            if (std::strcmp(key, "x") == 0) {
                value->x = component;
                return 0;
            }
            if (std::strcmp(key, "y") == 0) {
                value->y = component;
                return 0;
            }
            if (std::strcmp(key, "z") == 0) {
                value->z = component;
                return 0;
            }
            return luaL_error(state, "Unknown Vec3 field '%s'.", key);
        }

        int Vec4Index(lua_State* state)
        {
            const auto* value = static_cast<const glm::vec4*>(
                luaL_checkudata(state, 1, Vec4MetatableName));
            const char* key = luaL_checkstring(state, 2);
            if (std::strcmp(key, "x") == 0) {
                lua_pushnumber(state, static_cast<lua_Number>(value->x));
                return 1;
            }
            if (std::strcmp(key, "y") == 0) {
                lua_pushnumber(state, static_cast<lua_Number>(value->y));
                return 1;
            }
            if (std::strcmp(key, "z") == 0) {
                lua_pushnumber(state, static_cast<lua_Number>(value->z));
                return 1;
            }
            if (std::strcmp(key, "w") == 0) {
                lua_pushnumber(state, static_cast<lua_Number>(value->w));
                return 1;
            }
            lua_pushnil(state);
            return 1;
        }

        int Vec4NewIndex(lua_State* state)
        {
            auto* value = static_cast<glm::vec4*>(
                luaL_checkudata(state, 1, Vec4MetatableName));
            const char* key = luaL_checkstring(state, 2);
            const float component = static_cast<float>(luaL_checknumber(state, 3));
            if (std::strcmp(key, "x") == 0) {
                value->x = component;
                return 0;
            }
            if (std::strcmp(key, "y") == 0) {
                value->y = component;
                return 0;
            }
            if (std::strcmp(key, "z") == 0) {
                value->z = component;
                return 0;
            }
            if (std::strcmp(key, "w") == 0) {
                value->w = component;
                return 0;
            }
            return luaL_error(state, "Unknown Vec4 field '%s'.", key);
        }

        int QuatIndex(lua_State* state)
        {
            const auto* value = static_cast<const glm::quat*>(
                luaL_checkudata(state, 1, QuatMetatableName));
            const char* key = luaL_checkstring(state, 2);
            if (std::strcmp(key, "w") == 0) {
                lua_pushnumber(state, static_cast<lua_Number>(value->w));
                return 1;
            }
            if (std::strcmp(key, "x") == 0) {
                lua_pushnumber(state, static_cast<lua_Number>(value->x));
                return 1;
            }
            if (std::strcmp(key, "y") == 0) {
                lua_pushnumber(state, static_cast<lua_Number>(value->y));
                return 1;
            }
            if (std::strcmp(key, "z") == 0) {
                lua_pushnumber(state, static_cast<lua_Number>(value->z));
                return 1;
            }
            lua_pushnil(state);
            return 1;
        }

        int QuatNewIndex(lua_State* state)
        {
            auto* value = static_cast<glm::quat*>(
                luaL_checkudata(state, 1, QuatMetatableName));
            const char* key = luaL_checkstring(state, 2);
            const float component = static_cast<float>(luaL_checknumber(state, 3));
            if (std::strcmp(key, "w") == 0) {
                value->w = component;
                return 0;
            }
            if (std::strcmp(key, "x") == 0) {
                value->x = component;
                return 0;
            }
            if (std::strcmp(key, "y") == 0) {
                value->y = component;
                return 0;
            }
            if (std::strcmp(key, "z") == 0) {
                value->z = component;
                return 0;
            }
            return luaL_error(state, "Unknown Quat field '%s'.", key);
        }

        int Vec2Construct(lua_State* state)
        {
            const int argc = lua_gettop(state) - 1;
            if (argc == 0) {
                PushVec2(state, glm::vec2{0.0f});
                return 1;
            }
            if (argc == 2) {
                PushVec2(
                    state,
                    glm::vec2{
                        static_cast<float>(luaL_checknumber(state, 2)),
                        static_cast<float>(luaL_checknumber(state, 3))});
                return 1;
            }
            return luaL_error(state, "Vec2 constructor expects 0 or 2 arguments.");
        }

        int Vec3Construct(lua_State* state)
        {
            const int argc = lua_gettop(state) - 1;
            if (argc == 0) {
                PushVec3(state, glm::vec3{0.0f});
                return 1;
            }
            if (argc == 3) {
                PushVec3(
                    state,
                    glm::vec3{
                        static_cast<float>(luaL_checknumber(state, 2)),
                        static_cast<float>(luaL_checknumber(state, 3)),
                        static_cast<float>(luaL_checknumber(state, 4))});
                return 1;
            }
            return luaL_error(state, "Vec3 constructor expects 0 or 3 arguments.");
        }

        int Vec4Construct(lua_State* state)
        {
            const int argc = lua_gettop(state) - 1;
            if (argc == 0) {
                PushVec4(state, glm::vec4{0.0f});
                return 1;
            }
            if (argc == 4) {
                PushVec4(
                    state,
                    glm::vec4{
                        static_cast<float>(luaL_checknumber(state, 2)),
                        static_cast<float>(luaL_checknumber(state, 3)),
                        static_cast<float>(luaL_checknumber(state, 4)),
                        static_cast<float>(luaL_checknumber(state, 5))});
                return 1;
            }
            return luaL_error(state, "Vec4 constructor expects 0 or 4 arguments.");
        }

        int QuatConstruct(lua_State* state)
        {
            const int argc = lua_gettop(state) - 1;
            if (argc == 0) {
                PushQuat(state, glm::quat{1.0f, 0.0f, 0.0f, 0.0f});
                return 1;
            }
            if (argc == 4) {
                PushQuat(
                    state,
                    glm::quat{
                        static_cast<float>(luaL_checknumber(state, 2)),
                        static_cast<float>(luaL_checknumber(state, 3)),
                        static_cast<float>(luaL_checknumber(state, 4)),
                        static_cast<float>(luaL_checknumber(state, 5))});
                return 1;
            }
            return luaL_error(state, "Quat constructor expects 0 or 4 arguments.");
        }

        void RegisterConstructorGlobal(
            lua_State* state, const char* name, lua_CFunction ctor)
        {
            lua_newtable(state);
            lua_newtable(state);
            lua_pushcfunction(state, ctor);
            lua_setfield(state, -2, "__call");
            lua_setmetatable(state, -2);
            lua_setglobal(state, name);
        }

    } // namespace

    LuaRef::LuaRef(lua_State* state, int reference) noexcept
        : m_state(state), m_ref(reference)
    {}

    LuaRef::~LuaRef()
    {
        Reset();
    }

    LuaRef::LuaRef(LuaRef&& other) noexcept
        : m_state(other.m_state), m_ref(other.m_ref)
    {
        other.m_state = nullptr;
        other.m_ref = LUA_NOREF;
    }

    LuaRef& LuaRef::operator=(LuaRef&& other) noexcept
    {
        if (this != &other) {
            Reset();
            m_state = other.m_state;
            m_ref = other.m_ref;
            other.m_state = nullptr;
            other.m_ref = LUA_NOREF;
        }
        return *this;
    }

    LuaRef LuaRef::FromStack(lua_State* state, int index)
    {
        if (!state || lua_isnil(state, index)) {
            return {};
        }
        lua_pushvalue(state, index);
        return LuaRef{state, luaL_ref(state, LUA_REGISTRYINDEX)};
    }

    LuaRef LuaRef::FromStackPop(lua_State* state)
    {
        if (!state || lua_gettop(state) == 0) {
            return {};
        }
        if (lua_isnil(state, -1)) {
            lua_pop(state, 1);
            return {};
        }
        return LuaRef{state, luaL_ref(state, LUA_REGISTRYINDEX)};
    }

    LuaRef LuaRef::NewTable(lua_State* state)
    {
        lua_newtable(state);
        return FromStackPop(state);
    }

    void LuaRef::Reset() noexcept
    {
        if (m_state && m_ref != LUA_NOREF) {
            luaL_unref(m_state, LUA_REGISTRYINDEX, m_ref);
        }
        m_state = nullptr;
        m_ref = LUA_NOREF;
    }

    void LuaRef::Detach() noexcept
    {
        m_state = nullptr;
        m_ref = LUA_NOREF;
    }

    bool LuaRef::IsValid() const noexcept
    {
        return m_state != nullptr && m_ref != LUA_NOREF && m_ref != LUA_REFNIL;
    }

    void LuaRef::Push(lua_State* state) const noexcept
    {
        if (!IsValid() || !state) {
            lua_pushnil(state);
            return;
        }
        lua_rawgeti(state, LUA_REGISTRYINDEX, m_ref);
    }

    bool LuaRef::IsFunction(lua_State* state) const noexcept
    {
        if (!IsValid() || !state) {
            return false;
        }
        Push(state);
        const bool is_fn = lua_isfunction(state, -1) != 0;
        lua_pop(state, 1);
        return is_fn;
    }

    bool LuaRef::IsTable(lua_State* state) const noexcept
    {
        if (!IsValid() || !state) {
            return false;
        }
        Push(state);
        const bool is_tbl = lua_istable(state, -1) != 0;
        lua_pop(state, 1);
        return is_tbl;
    }

    void RegisterBuiltinTypes(lua_State* state)
    {
        if (luaL_newmetatable(state, CallbackMetatableName)) {
            lua_pushcfunction(state, &CallbackGc);
            lua_setfield(state, -2, "__gc");
        }
        lua_pop(state, 1);

        if (luaL_newmetatable(state, EntityMetatableName)) {
            lua_pushcfunction(state, &EntityIndex);
            lua_setfield(state, -2, "__index");
            lua_pushcfunction(state, &EntityNewIndex);
            lua_setfield(state, -2, "__newindex");
            lua_pushcfunction(state, &EntityEqual);
            lua_setfield(state, -2, "__eq");
        }
        lua_pop(state, 1);

        if (luaL_newmetatable(state, Vec2MetatableName)) {
            lua_pushcfunction(state, &Vec2Index);
            lua_setfield(state, -2, "__index");
            lua_pushcfunction(state, &Vec2NewIndex);
            lua_setfield(state, -2, "__newindex");
        }
        lua_pop(state, 1);

        if (luaL_newmetatable(state, Vec3MetatableName)) {
            lua_pushcfunction(state, &Vec3Index);
            lua_setfield(state, -2, "__index");
            lua_pushcfunction(state, &Vec3NewIndex);
            lua_setfield(state, -2, "__newindex");
        }
        lua_pop(state, 1);

        if (luaL_newmetatable(state, Vec4MetatableName)) {
            lua_pushcfunction(state, &Vec4Index);
            lua_setfield(state, -2, "__index");
            lua_pushcfunction(state, &Vec4NewIndex);
            lua_setfield(state, -2, "__newindex");
        }
        lua_pop(state, 1);

        if (luaL_newmetatable(state, QuatMetatableName)) {
            lua_pushcfunction(state, &QuatIndex);
            lua_setfield(state, -2, "__index");
            lua_pushcfunction(state, &QuatNewIndex);
            lua_setfield(state, -2, "__newindex");
        }
        lua_pop(state, 1);

        lua_newtable(state);
        lua_setglobal(state, "Entity");
        RegisterConstructorGlobal(state, "Vec2", &Vec2Construct);
        RegisterConstructorGlobal(state, "Vec3", &Vec3Construct);
        RegisterConstructorGlobal(state, "Vec4", &Vec4Construct);
        RegisterConstructorGlobal(state, "Quat", &QuatConstruct);
    }

    void PushEntity(lua_State* state, ECS::Entity entity)
    {
        auto* storage = static_cast<ECS::Entity*>(
            lua_newuserdata(state, sizeof(ECS::Entity)));
        new (storage) ECS::Entity(entity);
        luaL_getmetatable(state, EntityMetatableName);
        lua_setmetatable(state, -2);
    }

    void PushVec2(lua_State* state, const glm::vec2& value)
    {
        auto* storage = static_cast<glm::vec2*>(
            lua_newuserdata(state, sizeof(glm::vec2)));
        new (storage) glm::vec2(value);
        luaL_getmetatable(state, Vec2MetatableName);
        lua_setmetatable(state, -2);
    }

    void PushVec3(lua_State* state, const glm::vec3& value)
    {
        auto* storage = static_cast<glm::vec3*>(
            lua_newuserdata(state, sizeof(glm::vec3)));
        new (storage) glm::vec3(value);
        luaL_getmetatable(state, Vec3MetatableName);
        lua_setmetatable(state, -2);
    }

    void PushVec4(lua_State* state, const glm::vec4& value)
    {
        auto* storage = static_cast<glm::vec4*>(
            lua_newuserdata(state, sizeof(glm::vec4)));
        new (storage) glm::vec4(value);
        luaL_getmetatable(state, Vec4MetatableName);
        lua_setmetatable(state, -2);
    }

    void PushQuat(lua_State* state, const glm::quat& value)
    {
        auto* storage = static_cast<glm::quat*>(
            lua_newuserdata(state, sizeof(glm::quat)));
        new (storage) glm::quat(value);
        luaL_getmetatable(state, QuatMetatableName);
        lua_setmetatable(state, -2);
    }

    void PushValue(lua_State* state, bool value)
    {
        lua_pushboolean(state, value ? 1 : 0);
    }

    void PushValue(lua_State* state, std::int32_t value)
    {
        lua_pushnumber(state, static_cast<lua_Number>(value));
    }

    void PushValue(lua_State* state, std::uint32_t value)
    {
        lua_pushnumber(state, static_cast<lua_Number>(value));
    }

    void PushValue(lua_State* state, std::int64_t value)
    {
        lua_pushnumber(state, static_cast<lua_Number>(value));
    }

    void PushValue(lua_State* state, std::uint64_t value)
    {
        lua_pushnumber(state, static_cast<lua_Number>(value));
    }

    void PushValue(lua_State* state, float value)
    {
        lua_pushnumber(state, static_cast<lua_Number>(value));
    }

    void PushValue(lua_State* state, double value)
    {
        lua_pushnumber(state, static_cast<lua_Number>(value));
    }

    void PushValue(lua_State* state, const char* value)
    {
        lua_pushstring(state, value ? value : "");
    }

    void PushValue(lua_State* state, std::string_view value)
    {
        lua_pushlstring(state, value.data(), value.size());
    }

    void PushValue(lua_State* state, const std::string& value)
    {
        lua_pushlstring(state, value.data(), value.size());
    }

    void PushValue(lua_State* state, ECS::Entity value)
    {
        PushEntity(state, value);
    }

    void PushValue(lua_State* state, const glm::vec2& value)
    {
        PushVec2(state, value);
    }

    void PushValue(lua_State* state, const glm::vec3& value)
    {
        PushVec3(state, value);
    }

    void PushValue(lua_State* state, const glm::vec4& value)
    {
        PushVec4(state, value);
    }

    void PushValue(lua_State* state, const glm::quat& value)
    {
        PushQuat(state, value);
    }

    ECS::Entity CheckEntity(lua_State* state, int index)
    {
        return *static_cast<const ECS::Entity*>(
            luaL_checkudata(state, index, EntityMetatableName));
    }

    glm::vec2 CheckVec2(lua_State* state, int index)
    {
        return *static_cast<const glm::vec2*>(
            luaL_checkudata(state, index, Vec2MetatableName));
    }

    glm::vec3 CheckVec3(lua_State* state, int index)
    {
        return *static_cast<const glm::vec3*>(
            luaL_checkudata(state, index, Vec3MetatableName));
    }

    glm::vec4 CheckVec4(lua_State* state, int index)
    {
        return *static_cast<const glm::vec4*>(
            luaL_checkudata(state, index, Vec4MetatableName));
    }

    glm::quat CheckQuat(lua_State* state, int index)
    {
        return *static_cast<const glm::quat*>(
            luaL_checkudata(state, index, QuatMetatableName));
    }

    std::string CheckString(lua_State* state, int index)
    {
        std::size_t length = 0;
        const char* data = luaL_checklstring(state, index, &length);
        return std::string{data, length};
    }

    bool CheckBool(lua_State* state, int index)
    {
        luaL_checktype(state, index, LUA_TBOOLEAN);
        return lua_toboolean(state, index) != 0;
    }

    float CheckFloat(lua_State* state, int index)
    {
        return static_cast<float>(luaL_checknumber(state, index));
    }

    double CheckDouble(lua_State* state, int index)
    {
        return static_cast<double>(luaL_checknumber(state, index));
    }

    std::int32_t CheckInt32(lua_State* state, int index)
    {
        const double value = luaL_checknumber(state, index);
        if (!std::isfinite(value) ||
            value < static_cast<double>(std::numeric_limits<std::int32_t>::min()) ||
            value > static_cast<double>(std::numeric_limits<std::int32_t>::max())) {
            luaL_error(state, "Expected 32-bit signed integer.");
        }
        return static_cast<std::int32_t>(value);
    }

    std::uint32_t CheckUInt32(lua_State* state, int index)
    {
        const double value = luaL_checknumber(state, index);
        if (!std::isfinite(value) || value < 0.0 ||
            value > static_cast<double>(std::numeric_limits<std::uint32_t>::max())) {
            luaL_error(state, "Expected 32-bit unsigned integer.");
        }
        return static_cast<std::uint32_t>(value);
    }

    std::uint64_t CheckUInt64(lua_State* state, int index)
    {
        const double value = luaL_checknumber(state, index);
        if (!std::isfinite(value) || value < 0.0) {
            luaL_error(state, "Expected unsigned 64-bit integer.");
        }
        return static_cast<std::uint64_t>(value);
    }

    void PushCppFunction(
        lua_State* state, std::function<int(lua_State*)> callback)
    {
        void* storage = lua_newuserdata(state, sizeof(CallbackType));
        new (storage) CallbackType(std::move(callback));
        luaL_getmetatable(state, CallbackMetatableName);
        lua_setmetatable(state, -2);
        lua_pushcclosure(state, &CallbackTrampoline, 1);
    }

    void SetTableFunction(
        lua_State* state, int table_index, const char* name,
        std::function<int(lua_State*)> callback)
    {
        const int absolute_index = AbsIndex(state, table_index);
        PushCppFunction(state, std::move(callback));
        lua_setfield(state, absolute_index, name);
    }

    int PushBoolErrorTuple(
        lua_State* state, bool ok, std::string_view error)
    {
        lua_pushboolean(state, ok ? 1 : 0);
        lua_pushlstring(state, error.data(), error.size());
        return 2;
    }

    int PushNilErrorTuple(lua_State* state, std::string_view error)
    {
        lua_pushnil(state);
        lua_pushlstring(state, error.data(), error.size());
        return 2;
    }

    bool SetChunkEnvironment(
        lua_State* state, int chunk_index, int env_index)
    {
        const int abs_chunk = AbsIndex(state, chunk_index);
        const int abs_env = AbsIndex(state, env_index);
        lua_pushvalue(state, abs_env);
#if defined(LUA_VERSION_NUM) && LUA_VERSION_NUM >= 502
        const char* upvalue = lua_setupvalue(state, abs_chunk, 1);
        if (!upvalue) {
            lua_pop(state, 1);
            return false;
        }
        return true;
#else
        return lua_setfenv(state, abs_chunk) != 0;
#endif
    }

    bool LoadTextBuffer(
        lua_State* state, std::string_view source,
        std::string_view chunk_name, std::string& error)
    {
        const std::string chunk_str{chunk_name};
        const int status = luaL_loadbufferx(
            state, source.data(), source.size(), chunk_str.c_str(), "t");
        if (status != LUA_OK) {
            error = PopErrorString(state);
            return false;
        }
        return true;
    }

    std::string PopErrorString(lua_State* state)
    {
        if (lua_gettop(state) == 0) {
            return "Unknown Lua error.";
        }
        std::size_t length = 0;
        const char* message = lua_tolstring(state, -1, &length);
        std::string result = message
            ? std::string{message, length}
            : std::string{"Non-string Lua error."};
        lua_pop(state, 1);
        return result;
    }

    int AbsIndex(lua_State* state, int index) noexcept
    {
#if defined(LUA_VERSION_NUM) && LUA_VERSION_NUM >= 502
        return lua_absindex(state, index);
#else
        if (index > 0 || index <= LUA_REGISTRYINDEX) {
            return index;
        }
        return lua_gettop(state) + index + 1;
#endif
    }

    bool TableRawEquals(
        lua_State* state, int index, const char* field)
    {
        lua_getfield(state, index, field);
        const bool is_nil = lua_isnil(state, -1) != 0;
        lua_pop(state, 1);
        return !is_nil;
    }

} // namespace Stratium::Scripting::Detail
