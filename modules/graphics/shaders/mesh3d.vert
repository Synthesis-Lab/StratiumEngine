#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_color;
layout(location = 2) in vec2 in_uv;
layout(location = 3) in float in_alpha;
layout(location = 4) in float in_alpha_cutoff;

layout(set = 1, binding = 0) uniform SceneUniforms
{
    mat4 model_view_projection;
} scene;

layout(location = 0) out vec4 vertex_color;
layout(location = 1) out vec2 vertex_uv;
layout(location = 2) out float vertex_alpha_cutoff;

void main()
{
    gl_Position = scene.model_view_projection * vec4(in_position, 1.0);
    vertex_color = vec4(in_color, in_alpha);
    vertex_uv = in_uv;
    vertex_alpha_cutoff = in_alpha_cutoff;
}
