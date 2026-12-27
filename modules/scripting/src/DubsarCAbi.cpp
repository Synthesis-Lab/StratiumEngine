#include "DubsarCAbi.hpp"

#include "StratiumEngine/Core/Transform.hpp"
#include "StratiumEngine/Core/World.hpp"
#include "StratiumEngine/Input/InputManager.hpp"

#include <SDL3/SDL.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

namespace {

    constexpr uint32_t TypeI32 = 1;
    constexpr uint32_t TypeU32 = 2;
    constexpr uint32_t TypeF32 = 3;
    constexpr uint32_t TypeF64 = 4;

    constexpr uint32_t OpAdd = 1;
    constexpr uint32_t OpSub = 2;
    constexpr uint32_t OpMul = 3;
    constexpr uint32_t OpDiv = 4;
    constexpr uint32_t OpMod = 5;

    constexpr uint32_t MaxUtf8StringBytes = 1024u * 1024u;

    void SetError(stratium_dubsar_context* ctx, std::string_view message) noexcept
    {
        if (!ctx) {
            return;
        }
        try {
            ctx->last_error.assign(message.data(), message.size());
        } catch (...) {
            ctx->last_error.clear();
        }
    }

    void ClearError(stratium_dubsar_context* ctx) noexcept
    {
        if (ctx) {
            ctx->last_error.clear();
        }
    }

    bool IsFiniteVec3(const stratium_dubsar_vec3& value) noexcept
    {
        return std::isfinite(value.x) && std::isfinite(value.y) &&
               std::isfinite(value.z);
    }

    Stratium::ECS::Entity ToEntity(stratium_dubsar_entity entity) noexcept
    {
        return Stratium::ECS::Entity{entity.index, entity.generation};
    }

    stratium_dubsar_entity FromEntity(Stratium::ECS::Entity entity) noexcept
    {
        return stratium_dubsar_entity{entity.index, entity.generation};
    }

    bool CopyUtf8String(
        stratium_dubsar_context* ctx,
        const char* ptr,
        uint32_t len,
        std::string& out_text) noexcept
    {
        if (len > MaxUtf8StringBytes || (len > 0 && !ptr)) {
            SetError(ctx, "Dubsar string argument is invalid.");
            return false;
        }
        try {
            if (len == 0) {
                out_text.clear();
            } else {
                out_text.assign(ptr, len);
            }
            if (out_text.find('\0') != std::string::npos) {
                SetError(ctx, "Dubsar string argument contains a NUL byte.");
                return false;
            }
            return true;
        } catch (...) {
            SetError(ctx, "Out of memory copying Dubsar string argument.");
            return false;
        }
    }

    bool RequireInteger(
        stratium_dubsar_context* ctx,
        uint32_t type_code,
        double value,
        std::int64_t& out_value) noexcept
    {
        if (type_code != TypeI32 && type_code != TypeU32) {
            SetError(ctx, "DSL integer type code is not supported.");
            return false;
        }
        if (!std::isfinite(value) || std::trunc(value) != value) {
            SetError(ctx, "DSL integer operation requires an integral value.");
            return false;
        }
        const double minimum = type_code == TypeI32 ? -2147483648.0 : 0.0;
        const double maximum = type_code == TypeI32
            ? 2147483647.0 : 4294967295.0;
        if (value < minimum || value > maximum) {
            SetError(
                ctx, "DSL integer value is outside its declared type range.");
            return false;
        }
        out_value = static_cast<std::int64_t>(value);
        return true;
    }

    void AbiLastError(
        const stratium_dubsar_context* ctx,
        const char** out_ptr,
        uint32_t* out_len) noexcept
    {
        if (!out_ptr || !out_len) {
            return;
        }
        if (!ctx || ctx->last_error.empty()) {
            *out_ptr = "";
            *out_len = 0;
            return;
        }
        *out_ptr = ctx->last_error.c_str();
        *out_len = static_cast<uint32_t>(ctx->last_error.size());
    }

    stratium_dubsar_status AbiRuntimeQuit(stratium_dubsar_context* ctx) noexcept
    {
        if (!ctx) {
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        ClearError(ctx);
        if (!ctx->request_quit) {
            SetError(ctx, "Runtime quit service is unavailable.");
            return STRATIUM_DUBSAR_ERR_UNAVAILABLE;
        }
        try {
            ctx->request_quit();
            return STRATIUM_DUBSAR_OK;
        } catch (...) {
            SetError(ctx, "Runtime quit callback threw an exception.");
            return STRATIUM_DUBSAR_ERR_INTERNAL;
        }
    }

    stratium_dubsar_status AbiMathVec2(
        stratium_dubsar_context* ctx,
        float x,
        float y,
        stratium_dubsar_vec2* out_value) noexcept
    {
        if (!out_value) {
            SetError(ctx, "math.vec2 output pointer is null.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        ClearError(ctx);
        out_value->x = x;
        out_value->y = y;
        return STRATIUM_DUBSAR_OK;
    }

    stratium_dubsar_status AbiMathVec3(
        stratium_dubsar_context* ctx,
        float x,
        float y,
        float z,
        stratium_dubsar_vec3* out_value) noexcept
    {
        if (!out_value) {
            SetError(ctx, "math.vec3 output pointer is null.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        ClearError(ctx);
        out_value->x = x;
        out_value->y = y;
        out_value->z = z;
        return STRATIUM_DUBSAR_OK;
    }

    stratium_dubsar_status AbiMathVec4(
        stratium_dubsar_context* ctx,
        float x,
        float y,
        float z,
        float w,
        stratium_dubsar_vec4* out_value) noexcept
    {
        if (!out_value) {
            SetError(ctx, "math.vec4 output pointer is null.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        ClearError(ctx);
        out_value->x = x;
        out_value->y = y;
        out_value->z = z;
        out_value->w = w;
        return STRATIUM_DUBSAR_OK;
    }

    stratium_dubsar_status AbiMathQuat(
        stratium_dubsar_context* ctx,
        float w,
        float x,
        float y,
        float z,
        stratium_dubsar_quat* out_value) noexcept
    {
        if (!out_value) {
            SetError(ctx, "math.quat output pointer is null.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        ClearError(ctx);
        const float length_squared = w * w + x * x + y * y + z * z;
        if (!std::isfinite(length_squared) ||
            length_squared <= std::numeric_limits<float>::epsilon()) {
            SetError(ctx, "Quaternion values must be finite and non-zero.");
            return STRATIUM_DUBSAR_ERR_NUMERIC;
        }
        const glm::quat normalized = glm::normalize(glm::quat{w, x, y, z});
        out_value->w = normalized.w;
        out_value->x = normalized.x;
        out_value->y = normalized.y;
        out_value->z = normalized.z;
        return STRATIUM_DUBSAR_OK;
    }

    stratium_dubsar_status AbiMathLengthVec2(
        stratium_dubsar_context* ctx,
        stratium_dubsar_vec2 value,
        float* out_length) noexcept
    {
        if (!out_length) {
            SetError(ctx, "math.length output pointer is null.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        ClearError(ctx);
        *out_length = glm::length(glm::vec2{value.x, value.y});
        return STRATIUM_DUBSAR_OK;
    }

    stratium_dubsar_status AbiMathLengthVec3(
        stratium_dubsar_context* ctx,
        stratium_dubsar_vec3 value,
        float* out_length) noexcept
    {
        if (!out_length) {
            SetError(ctx, "math.length output pointer is null.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        ClearError(ctx);
        *out_length = glm::length(glm::vec3{value.x, value.y, value.z});
        return STRATIUM_DUBSAR_OK;
    }

    stratium_dubsar_status AbiMathLengthVec4(
        stratium_dubsar_context* ctx,
        stratium_dubsar_vec4 value,
        float* out_length) noexcept
    {
        if (!out_length) {
            SetError(ctx, "math.length output pointer is null.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        ClearError(ctx);
        *out_length = glm::length(
            glm::vec4{value.x, value.y, value.z, value.w});
        return STRATIUM_DUBSAR_OK;
    }

    stratium_dubsar_status AbiEntityCreate(
        stratium_dubsar_context* ctx,
        const char* name_ptr,
        uint32_t name_len,
        stratium_dubsar_entity* out_entity) noexcept
    {
        if (!ctx || !out_entity) {
            SetError(ctx, "entity.create received a null pointer.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        ClearError(ctx);
        if (!ctx->world) {
            SetError(ctx, "World service is unavailable.");
            return STRATIUM_DUBSAR_ERR_UNAVAILABLE;
        }
        std::string name;
        if (!CopyUtf8String(ctx, name_ptr, name_len, name)) {
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        try {
            *out_entity = FromEntity(ctx->world->CreateEntity(name));
            return STRATIUM_DUBSAR_OK;
        } catch (...) {
            SetError(ctx, "entity.create failed unexpectedly.");
            return STRATIUM_DUBSAR_ERR_INTERNAL;
        }
    }

    stratium_dubsar_status AbiEntityDestroy(
        stratium_dubsar_context* ctx,
        stratium_dubsar_entity entity,
        uint8_t* out_destroyed) noexcept
    {
        if (!ctx || !out_destroyed) {
            SetError(ctx, "entity.destroy received a null pointer.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        ClearError(ctx);
        if (!ctx->world) {
            SetError(ctx, "World service is unavailable.");
            return STRATIUM_DUBSAR_ERR_UNAVAILABLE;
        }
        try {
            const auto ecs_entity = ToEntity(entity);
            *out_destroyed = (ctx->world->IsAlive(ecs_entity) &&
                              ctx->world->DestroyEntity(ecs_entity))
                ? 1
                : 0;
            return STRATIUM_DUBSAR_OK;
        } catch (...) {
            SetError(ctx, "entity.destroy failed unexpectedly.");
            return STRATIUM_DUBSAR_ERR_INTERNAL;
        }
    }

    stratium_dubsar_status AbiEntityIsAlive(
        stratium_dubsar_context* ctx,
        stratium_dubsar_entity entity,
        uint8_t* out_alive) noexcept
    {
        if (!ctx || !out_alive) {
            SetError(ctx, "entity.is_alive received a null pointer.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        ClearError(ctx);
        if (!ctx->world) {
            SetError(ctx, "World service is unavailable.");
            return STRATIUM_DUBSAR_ERR_UNAVAILABLE;
        }
        try {
            *out_alive = ctx->world->IsAlive(ToEntity(entity)) ? 1 : 0;
            return STRATIUM_DUBSAR_OK;
        } catch (...) {
            SetError(ctx, "entity.is_alive failed unexpectedly.");
            return STRATIUM_DUBSAR_ERR_INTERNAL;
        }
    }

    stratium_dubsar_status AbiInputQueryKey(
        stratium_dubsar_context* ctx,
        const char* name_ptr,
        uint32_t name_len,
        bool was_pressed,
        uint8_t* out_state) noexcept
    {
        if (!ctx || !out_state) {
            SetError(ctx, "Input query received a null pointer.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        ClearError(ctx);
        std::string key_name;
        if (!CopyUtf8String(ctx, name_ptr, name_len, key_name)) {
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        const auto scancode = SDL_GetScancodeFromName(key_name.c_str());
        if (scancode == SDL_SCANCODE_UNKNOWN) {
            SetError(ctx, "Unknown SDL scancode name.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        if (!ctx->input) {
            *out_state = 0;
            return STRATIUM_DUBSAR_OK;
        }
        try {
            const bool active = was_pressed
                ? ctx->input->WasKeyPressed(scancode)
                : ctx->input->IsKeyDown(scancode);
            *out_state = active ? 1 : 0;
            return STRATIUM_DUBSAR_OK;
        } catch (...) {
            SetError(ctx, "Input query failed unexpectedly.");
            return STRATIUM_DUBSAR_ERR_INTERNAL;
        }
    }

    stratium_dubsar_status AbiInputIsKeyDown(
        stratium_dubsar_context* ctx,
        const char* name_ptr,
        uint32_t name_len,
        uint8_t* out_down) noexcept
    {
        return AbiInputQueryKey(ctx, name_ptr, name_len, false, out_down);
    }

    stratium_dubsar_status AbiInputWasKeyPressed(
        stratium_dubsar_context* ctx,
        const char* name_ptr,
        uint32_t name_len,
        uint8_t* out_pressed) noexcept
    {
        return AbiInputQueryKey(ctx, name_ptr, name_len, true, out_pressed);
    }

    stratium_dubsar_status AbiTransformGetPosition(
        stratium_dubsar_context* ctx,
        stratium_dubsar_entity entity,
        stratium_dubsar_vec3* out_position,
        uint8_t* out_found) noexcept
    {
        if (!ctx || !out_position || !out_found) {
            SetError(ctx, "transform.get_position received a null pointer.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        ClearError(ctx);
        if (!ctx->world) {
            SetError(ctx, "World service is unavailable.");
            return STRATIUM_DUBSAR_ERR_UNAVAILABLE;
        }
        try {
            const auto ecs_entity = ToEntity(entity);
            if (!ctx->world->IsAlive(ecs_entity)) {
                *out_found = 0;
                return STRATIUM_DUBSAR_OK;
            }
            const auto* transform = ctx->world->TryGetTransform(ecs_entity);
            if (!transform) {
                *out_found = 0;
                return STRATIUM_DUBSAR_OK;
            }
            const auto position = transform->GetLocalPosition();
            out_position->x = position.x;
            out_position->y = position.y;
            out_position->z = position.z;
            *out_found = 1;
            return STRATIUM_DUBSAR_OK;
        } catch (...) {
            SetError(ctx, "transform.get_position failed unexpectedly.");
            return STRATIUM_DUBSAR_ERR_INTERNAL;
        }
    }

    stratium_dubsar_status AbiTransformSetPosition(
        stratium_dubsar_context* ctx,
        stratium_dubsar_entity entity,
        stratium_dubsar_vec3 position,
        uint8_t* out_ok) noexcept
    {
        if (!ctx || !out_ok) {
            SetError(ctx, "transform.set_position received a null pointer.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        ClearError(ctx);
        if (!ctx->world) {
            SetError(ctx, "World service is unavailable.");
            return STRATIUM_DUBSAR_ERR_UNAVAILABLE;
        }
        try {
            const auto ecs_entity = ToEntity(entity);
            if (!ctx->world->IsAlive(ecs_entity) || !IsFiniteVec3(position)) {
                *out_ok = 0;
                return STRATIUM_DUBSAR_OK;
            }
            auto* transform = ctx->world->TryGetTransform(ecs_entity);
            if (!transform) {
                transform = &ctx->world->AddTransform(ecs_entity);
            }
            transform->SetLocalPosition(
                glm::vec3{position.x, position.y, position.z});
            *out_ok = 1;
            return STRATIUM_DUBSAR_OK;
        } catch (...) {
            SetError(ctx, "transform.set_position failed unexpectedly.");
            return STRATIUM_DUBSAR_ERR_INTERNAL;
        }
    }

    stratium_dubsar_status AbiTransformTranslate(
        stratium_dubsar_context* ctx,
        stratium_dubsar_entity entity,
        stratium_dubsar_vec3 offset,
        uint8_t* out_ok) noexcept
    {
        if (!ctx || !out_ok) {
            SetError(ctx, "transform.translate received a null pointer.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        ClearError(ctx);
        if (!ctx->world) {
            SetError(ctx, "World service is unavailable.");
            return STRATIUM_DUBSAR_ERR_UNAVAILABLE;
        }
        try {
            const auto ecs_entity = ToEntity(entity);
            if (!ctx->world->IsAlive(ecs_entity) || !IsFiniteVec3(offset)) {
                *out_ok = 0;
                return STRATIUM_DUBSAR_OK;
            }
            auto* transform = ctx->world->TryGetTransform(ecs_entity);
            if (!transform) {
                transform = &ctx->world->AddTransform(ecs_entity);
            }
            transform->SetLocalPosition(
                transform->GetLocalPosition() +
                glm::vec3{offset.x, offset.y, offset.z});
            *out_ok = 1;
            return STRATIUM_DUBSAR_OK;
        } catch (...) {
            SetError(ctx, "transform.translate failed unexpectedly.");
            return STRATIUM_DUBSAR_ERR_INTERNAL;
        }
    }

    stratium_dubsar_status AbiNumericCast(
        stratium_dubsar_context* ctx,
        uint32_t type_code,
        double value,
        double* out_result) noexcept
    {
        if (!out_result) {
            SetError(ctx, "numeric_cast output pointer is null.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        ClearError(ctx);
        if (type_code == TypeI32 || type_code == TypeU32) {
            std::int64_t integer_value = 0;
            if (!RequireInteger(ctx, type_code, value, integer_value)) {
                return STRATIUM_DUBSAR_ERR_NUMERIC;
            }
            *out_result = value;
            return STRATIUM_DUBSAR_OK;
        }
        if (type_code == TypeF32) {
            *out_result = static_cast<double>(static_cast<float>(value));
            return STRATIUM_DUBSAR_OK;
        }
        if (type_code == TypeF64) {
            *out_result = value;
            return STRATIUM_DUBSAR_OK;
        }
        SetError(ctx, "DSL numeric cast target is not supported.");
        return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
    }

    stratium_dubsar_status AbiNumericIntegerOp(
        stratium_dubsar_context* ctx,
        uint32_t type_code,
        uint32_t op_code,
        double left_value,
        double right_value,
        double* out_result) noexcept
    {
        if (!out_result) {
            SetError(ctx, "numeric_integer_op output pointer is null.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        ClearError(ctx);
        std::int64_t left = 0;
        std::int64_t right = 0;
        if (!RequireInteger(ctx, type_code, left_value, left) ||
            !RequireInteger(ctx, type_code, right_value, right)) {
            return STRATIUM_DUBSAR_ERR_NUMERIC;
        }
        double result = 0.0;
        switch (op_code) {
        case OpAdd:
            result = left_value + right_value;
            break;
        case OpSub:
            result = left_value - right_value;
            break;
        case OpMul:
            result = left_value * right_value;
            break;
        case OpDiv:
            if (right == 0) {
                SetError(ctx, "DSL integer division by zero.");
                return STRATIUM_DUBSAR_ERR_NUMERIC;
            }
            if (type_code == TypeI32 && left == -2147483648LL && right == -1) {
                SetError(
                    ctx, "DSL integer value is outside its declared type range.");
                return STRATIUM_DUBSAR_ERR_NUMERIC;
            }
            result = static_cast<double>(left / right);
            break;
        case OpMod:
            if (right == 0) {
                SetError(ctx, "DSL integer remainder by zero.");
                return STRATIUM_DUBSAR_ERR_NUMERIC;
            }
            if (type_code == TypeI32 && left == -2147483648LL && right == -1) {
                SetError(
                    ctx, "DSL integer value is outside its declared type range.");
                return STRATIUM_DUBSAR_ERR_NUMERIC;
            }
            result = static_cast<double>(left % right);
            break;
        default:
            SetError(ctx, "DSL integer operation is not supported.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        std::int64_t checked = 0;
        if (!RequireInteger(ctx, type_code, result, checked)) {
            return STRATIUM_DUBSAR_ERR_NUMERIC;
        }
        *out_result = result;
        return STRATIUM_DUBSAR_OK;
    }

    stratium_dubsar_status AbiNumericFloatOp(
        stratium_dubsar_context* ctx,
        uint32_t type_code,
        uint32_t op_code,
        double left,
        double right,
        double* out_result) noexcept
    {
        if (!out_result) {
            SetError(ctx, "numeric_float_op output pointer is null.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        ClearError(ctx);
        double result = 0.0;
        switch (op_code) {
        case OpAdd:
            result = left + right;
            break;
        case OpSub:
            result = left - right;
            break;
        case OpMul:
            result = left * right;
            break;
        case OpDiv:
            result = left / right;
            break;
        case OpMod:
            result = std::fmod(left, right);
            break;
        default:
            SetError(ctx, "DSL floating-point operation is not supported.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        *out_result = type_code == TypeF32
            ? static_cast<double>(static_cast<float>(result))
            : result;
        return STRATIUM_DUBSAR_OK;
    }

    stratium_dubsar_status AbiNumericNegate(
        stratium_dubsar_context* ctx,
        uint32_t type_code,
        double value,
        double* out_result) noexcept
    {
        if (!out_result) {
            SetError(ctx, "numeric_negate output pointer is null.");
            return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
        }
        ClearError(ctx);
        if (type_code == TypeI32 || type_code == TypeU32) {
            std::int64_t integer_value = 0;
            if (!RequireInteger(ctx, type_code, value, integer_value)) {
                return STRATIUM_DUBSAR_ERR_NUMERIC;
            }
            const double negated = -value;
            if (!RequireInteger(ctx, type_code, negated, integer_value)) {
                return STRATIUM_DUBSAR_ERR_NUMERIC;
            }
            *out_result = negated;
            return STRATIUM_DUBSAR_OK;
        }
        if (type_code == TypeF32) {
            *out_result = static_cast<double>(static_cast<float>(-value));
            return STRATIUM_DUBSAR_OK;
        }
        if (type_code == TypeF64) {
            *out_result = -value;
            return STRATIUM_DUBSAR_OK;
        }
        SetError(ctx, "DSL unary negation type is not supported.");
        return STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT;
    }

} // namespace

namespace Stratium::Scripting::Detail {

    stratium_dubsar_abi MakeDubsarAbi(stratium_dubsar_context* context) noexcept
    {
        stratium_dubsar_abi abi{};
        abi.context = context;
        abi.last_error = &AbiLastError;
        abi.runtime_quit = &AbiRuntimeQuit;
        abi.math_vec2 = &AbiMathVec2;
        abi.math_vec3 = &AbiMathVec3;
        abi.math_vec4 = &AbiMathVec4;
        abi.math_quat = &AbiMathQuat;
        abi.math_length_vec2 = &AbiMathLengthVec2;
        abi.math_length_vec3 = &AbiMathLengthVec3;
        abi.math_length_vec4 = &AbiMathLengthVec4;
        abi.entity_create = &AbiEntityCreate;
        abi.entity_destroy = &AbiEntityDestroy;
        abi.entity_is_alive = &AbiEntityIsAlive;
        abi.input_is_key_down = &AbiInputIsKeyDown;
        abi.input_was_key_pressed = &AbiInputWasKeyPressed;
        abi.transform_get_position = &AbiTransformGetPosition;
        abi.transform_set_position = &AbiTransformSetPosition;
        abi.transform_translate = &AbiTransformTranslate;
        abi.numeric_cast = &AbiNumericCast;
        abi.numeric_integer_op = &AbiNumericIntegerOp;
        abi.numeric_float_op = &AbiNumericFloatOp;
        abi.numeric_negate = &AbiNumericNegate;
        return abi;
    }

} // namespace Stratium::Scripting::Detail
