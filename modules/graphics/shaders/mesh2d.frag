#version 450

layout(location = 0) in vec4 vertex_color;
layout(location = 1) in vec2 vertex_uv;
layout(location = 0) out vec4 out_color;

layout(set = 2, binding = 0) uniform sampler2D sprite_texture;

layout(set = 3, binding = 0) uniform SpriteUniforms
{
    vec4 tint;
} sprite;

void main()
{
    out_color = texture(sprite_texture, vertex_uv) * vertex_color * sprite.tint;
}
