#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_color;

layout(set = 1, binding = 0) uniform SceneUniforms
{
    mat4 model_view_projection;
} scene;

layout(location = 0) out vec3 vertex_color;

void main()
{
    gl_Position = scene.model_view_projection * vec4(in_position, 1.0);
    vertex_color = in_color;
}
