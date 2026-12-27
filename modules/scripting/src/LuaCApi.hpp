#pragma once

#include "StratiumEngine/ECS/Entity.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
extern "C" {
#include <lua.h>
#include <lauxlib.h>
}

#ifndef LUA_OK
#define LUA_OK 0
#endif

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace Stratium::Scripting::Detail {

    class LuaRef
    {
    public:
        LuaRef() = default;
        LuaRef(lua_State* state, int reference) noexcept;
        ~LuaRef();

        LuaRef(const LuaRef&) = delete;
        LuaRef& operator=(const LuaRef&) = delete;
        LuaRef(LuaRef&& other) noexcept;
        LuaRef& operator=(LuaRef&& other) noexcept;

        [[nodiscard]] static LuaRef FromStack(lua_State* state, int index);
        [[nodiscard]] static LuaRef FromStackPop(lua_State* state);
        [[nodiscard]] static LuaRef NewTable(lua_State* state);

        void Reset() noexcept;
        void Detach() noexcept;

        [[nodiscard]] bool IsValid() const noexcept;
        [[nodiscard]] lua_State* GetState() const noexcept { return m_state; }
        [[nodiscard]] int GetRef() const noexcept { return m_ref; }

        void Push(lua_State* state) const noexcept;
        [[nodiscard]] bool IsFunction(lua_State* state) const noexcept;
        [[nodiscard]] bool IsTable(lua_State* state) const noexcept;

    private:
        lua_State* m_state = nullptr;
        int m_ref = LUA_NOREF;
    };

    void RegisterBuiltinTypes(lua_State* state);

    void PushEntity(lua_State* state, ECS::Entity entity);
    void PushVec2(lua_State* state, const glm::vec2& value);
    void PushVec3(lua_State* state, const glm::vec3& value);
    void PushVec4(lua_State* state, const glm::vec4& value);
    void PushQuat(lua_State* state, const glm::quat& value);

    void PushValue(lua_State* state, bool value);
    void PushValue(lua_State* state, std::int32_t value);
    void PushValue(lua_State* state, std::uint32_t value);
    void PushValue(lua_State* state, std::int64_t value);
    void PushValue(lua_State* state, std::uint64_t value);
    void PushValue(lua_State* state, float value);
    void PushValue(lua_State* state, double value);
    void PushValue(lua_State* state, const char* value);
    void PushValue(lua_State* state, std::string_view value);
    void PushValue(lua_State* state, const std::string& value);
    void PushValue(lua_State* state, ECS::Entity value);
    void PushValue(lua_State* state, const glm::vec2& value);
    void PushValue(lua_State* state, const glm::vec3& value);
    void PushValue(lua_State* state, const glm::vec4& value);
    void PushValue(lua_State* state, const glm::quat& value);

    ECS::Entity CheckEntity(lua_State* state, int index);
    glm::vec2 CheckVec2(lua_State* state, int index);
    glm::vec3 CheckVec3(lua_State* state, int index);
    glm::vec4 CheckVec4(lua_State* state, int index);
    glm::quat CheckQuat(lua_State* state, int index);

    std::string CheckString(lua_State* state, int index);
    bool CheckBool(lua_State* state, int index);
    float CheckFloat(lua_State* state, int index);
    double CheckDouble(lua_State* state, int index);
    std::int32_t CheckInt32(lua_State* state, int index);
    std::uint32_t CheckUInt32(lua_State* state, int index);
    std::uint64_t CheckUInt64(lua_State* state, int index);

    [[nodiscard]] int AbsIndex(lua_State* state, int index) noexcept;

    void PushCppFunction(
        lua_State* state, std::function<int(lua_State*)> callback);

    void SetTableFunction(
        lua_State* state, int table_index, const char* name,
        std::function<int(lua_State*)> callback);

    template <typename Value>
    void SetTableField(
        lua_State* state, int table_index, const char* name,
        const Value& value)
    {
        const int absolute_index = AbsIndex(state, table_index);
        PushValue(state, value);
        lua_setfield(state, absolute_index, name);
    }

    int PushBoolErrorTuple(
        lua_State* state, bool ok, std::string_view error);

    int PushNilErrorTuple(lua_State* state, std::string_view error);

    bool SetChunkEnvironment(
        lua_State* state, int chunk_index, int env_index);

    bool LoadTextBuffer(
        lua_State* state, std::string_view source,
        std::string_view chunk_name, std::string& error);

    std::string PopErrorString(lua_State* state);

    [[nodiscard]] bool TableRawEquals(
        lua_State* state, int index, const char* field);

} // namespace Stratium::Scripting::Detail
