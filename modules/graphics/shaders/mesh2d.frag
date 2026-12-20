#version 450

layout(location = 0) in vec4 vertex_color;
layout(location = 1) in vec2 vertex_uv;
layout(location = 0) out vec4 out_color;

layout(set = 2, binding = 0) uniform sampler2D sprite_texture;

layout(set = 3, binding = 0) uniform SpriteUniforms
{
    vec4 tint;
    vec4 texture_region;
} sprite;

void main()
{
    vec2 uv = sprite.texture_region.xy +
        vertex_uv * sprite.texture_region.zw;
    out_color = texture(sprite_texture, uv) * vertex_color * sprite.tint;
}
