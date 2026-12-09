#version 450

layout(location = 0) in vec4 vertex_color;
layout(location = 1) in vec2 vertex_uv;
layout(location = 2) in float vertex_alpha_cutoff;
layout(location = 0) out vec4 out_color;

layout(set = 2, binding = 0) uniform sampler2D base_color_texture;

void main()
{
    vec4 base_color = texture(base_color_texture, vertex_uv) * vertex_color;
    if (base_color.a < vertex_alpha_cutoff) {
        discard;
    }
    out_color = base_color;
}
