#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct stratium_dubsar_context stratium_dubsar_context;

typedef struct stratium_dubsar_entity
{
    uint32_t index;
    uint32_t generation;
} stratium_dubsar_entity;

typedef struct stratium_dubsar_vec2
{
    float x;
    float y;
} stratium_dubsar_vec2;

typedef struct stratium_dubsar_vec3
{
    float x;
    float y;
    float z;
} stratium_dubsar_vec3;

typedef struct stratium_dubsar_vec4
{
    float x;
    float y;
    float z;
    float w;
} stratium_dubsar_vec4;

typedef struct stratium_dubsar_quat
{
    float w;
    float x;
    float y;
    float z;
} stratium_dubsar_quat;

typedef enum stratium_dubsar_status
{
    STRATIUM_DUBSAR_OK = 0,
    STRATIUM_DUBSAR_ERR_INVALID_ARGUMENT = 1,
    STRATIUM_DUBSAR_ERR_UNAVAILABLE = 2,
    STRATIUM_DUBSAR_ERR_NUMERIC = 3,
    STRATIUM_DUBSAR_ERR_INTERNAL = 4
} stratium_dubsar_status;

typedef struct stratium_dubsar_abi
{
    stratium_dubsar_context* context;

    void (*last_error)(
        const stratium_dubsar_context* ctx,
        const char** out_ptr,
        uint32_t* out_len);

    stratium_dubsar_status (*runtime_quit)(
        stratium_dubsar_context* ctx);

    stratium_dubsar_status (*math_vec2)(
        stratium_dubsar_context* ctx,
        float x,
        float y,
        stratium_dubsar_vec2* out_value);

    stratium_dubsar_status (*math_vec3)(
        stratium_dubsar_context* ctx,
        float x,
        float y,
        float z,
        stratium_dubsar_vec3* out_value);

    stratium_dubsar_status (*math_vec4)(
        stratium_dubsar_context* ctx,
        float x,
        float y,
        float z,
        float w,
        stratium_dubsar_vec4* out_value);

    stratium_dubsar_status (*math_quat)(
        stratium_dubsar_context* ctx,
        float w,
        float x,
        float y,
        float z,
        stratium_dubsar_quat* out_value);

    stratium_dubsar_status (*math_length_vec2)(
        stratium_dubsar_context* ctx,
        stratium_dubsar_vec2 value,
        float* out_length);

    stratium_dubsar_status (*math_length_vec3)(
        stratium_dubsar_context* ctx,
        stratium_dubsar_vec3 value,
        float* out_length);

    stratium_dubsar_status (*math_length_vec4)(
        stratium_dubsar_context* ctx,
        stratium_dubsar_vec4 value,
        float* out_length);

    stratium_dubsar_status (*entity_create)(
        stratium_dubsar_context* ctx,
        const char* name_ptr,
        uint32_t name_len,
        stratium_dubsar_entity* out_entity);

    stratium_dubsar_status (*entity_destroy)(
        stratium_dubsar_context* ctx,
        stratium_dubsar_entity entity,
        uint8_t* out_destroyed);

    stratium_dubsar_status (*entity_is_alive)(
        stratium_dubsar_context* ctx,
        stratium_dubsar_entity entity,
        uint8_t* out_alive);

    stratium_dubsar_status (*input_is_key_down)(
        stratium_dubsar_context* ctx,
        const char* name_ptr,
        uint32_t name_len,
        uint8_t* out_down);

    stratium_dubsar_status (*input_was_key_pressed)(
        stratium_dubsar_context* ctx,
        const char* name_ptr,
        uint32_t name_len,
        uint8_t* out_pressed);

    stratium_dubsar_status (*transform_get_position)(
        stratium_dubsar_context* ctx,
        stratium_dubsar_entity entity,
        stratium_dubsar_vec3* out_position,
        uint8_t* out_found);

    stratium_dubsar_status (*transform_set_position)(
        stratium_dubsar_context* ctx,
        stratium_dubsar_entity entity,
        stratium_dubsar_vec3 position,
        uint8_t* out_ok);

    stratium_dubsar_status (*transform_translate)(
        stratium_dubsar_context* ctx,
        stratium_dubsar_entity entity,
        stratium_dubsar_vec3 offset,
        uint8_t* out_ok);

    stratium_dubsar_status (*numeric_cast)(
        stratium_dubsar_context* ctx,
        uint32_t type_code,
        double value,
        double* out_result);

    stratium_dubsar_status (*numeric_integer_op)(
        stratium_dubsar_context* ctx,
        uint32_t type_code,
        uint32_t op_code,
        double left,
        double right,
        double* out_result);

    stratium_dubsar_status (*numeric_float_op)(
        stratium_dubsar_context* ctx,
        uint32_t type_code,
        uint32_t op_code,
        double left,
        double right,
        double* out_result);

    stratium_dubsar_status (*numeric_negate)(
        stratium_dubsar_context* ctx,
        uint32_t type_code,
        double value,
        double* out_result);
} stratium_dubsar_abi;

#ifdef __cplusplus
}
#endif
