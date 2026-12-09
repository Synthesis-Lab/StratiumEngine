#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_color;
layout(location = 2) in vec2 in_uv;
layout(location = 3) in float in_alpha;
layout(location = 4) in float in_alpha_cutoff;
layout(location = 5) in vec3 in_normal;
layout(location = 6) in float in_metallic;
layout(location = 7) in float in_roughness;
layout(location = 8) in float in_lighting_enabled;

layout(set = 1, binding = 0) uniform SceneUniforms
{
    mat4 model_view_projection;
    mat4 model;
    mat4 normal_matrix;
    vec4 camera_position;
} scene;

layout(location = 0) out vec4 vertex_color;
layout(location = 1) out vec2 vertex_uv;
layout(location = 2) out float vertex_alpha_cutoff;
layout(location = 3) out vec3 vertex_normal;
layout(location = 4) out vec3 vertex_world_position;
layout(location = 5) out float vertex_metallic;
layout(location = 6) out float vertex_roughness;
layout(location = 7) out float vertex_lighting_enabled;
layout(location = 8) flat out vec3 vertex_camera_position;

void main()
{
    vec4 world_position = scene.model * vec4(in_position, 1.0);
    gl_Position = scene.model_view_projection * vec4(in_position, 1.0);
    vertex_color = vec4(in_color, in_alpha);
    vertex_uv = in_uv;
    vertex_alpha_cutoff = in_alpha_cutoff;
    vertex_normal = normalize(mat3(scene.normal_matrix) * in_normal);
    vertex_world_position = world_position.xyz;
    vertex_metallic = in_metallic;
    vertex_roughness = in_roughness;
    vertex_lighting_enabled = in_lighting_enabled;
    vertex_camera_position = scene.camera_position.xyz;
}
