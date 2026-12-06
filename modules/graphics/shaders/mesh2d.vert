#version 450

layout(location = 0) in vec2 in_position;
layout(location = 1) in vec4 in_color;
layout(location = 2) in vec2 in_uv;

layout(set = 1, binding = 0) uniform SceneUniforms
{
    mat4 projection;
} scene;

layout(location = 0) out vec4 vertex_color;
layout(location = 1) out vec2 vertex_uv;

void main()
{
    gl_Position = scene.projection * vec4(in_position, 0.0, 1.0);
    vertex_color = in_color;
    vertex_uv = in_uv;
}
