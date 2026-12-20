#version 450

layout(location = 0) in vec4 vertex_color;
layout(location = 1) in vec2 vertex_uv;
layout(location = 2) in float vertex_alpha_cutoff;
layout(location = 3) in vec3 vertex_normal;
layout(location = 4) in vec3 vertex_world_position;
layout(location = 5) in float vertex_metallic;
layout(location = 6) in float vertex_roughness;
layout(location = 7) in float vertex_lighting_enabled;
layout(location = 8) flat in vec3 vertex_camera_position;
layout(location = 0) out vec4 out_color;

layout(set = 2, binding = 0) uniform sampler2D base_color_texture;
layout(set = 3, binding = 0) uniform LightUniforms
{
    vec4 direction_and_type;
    vec4 position;
    vec4 color_and_intensity;
} light;

const float PI = 3.14159265359;

float DistributionGGX(vec3 normal, vec3 halfway, float roughness)
{
    float alpha = roughness * roughness;
    float alpha_squared = alpha * alpha;
    float normal_halfway = max(dot(normal, halfway), 0.0);
    float denominator = normal_halfway * normal_halfway *
        (alpha_squared - 1.0) + 1.0;
    return alpha_squared / max(PI * denominator * denominator, 0.0001);
}

float GeometrySchlickGGX(float normal_direction, float roughness)
{
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return normal_direction /
        max(normal_direction * (1.0 - k) + k, 0.0001);
}

vec3 FresnelSchlick(float view_halfway, vec3 f0)
{
    return f0 + (1.0 - f0) * pow(1.0 - view_halfway, 5.0);
}

void main()
{
    vec4 base_color = texture(base_color_texture, vertex_uv) * vertex_color;
    if (base_color.a < vertex_alpha_cutoff) {
        discard;
    }

    if (vertex_lighting_enabled < 0.5) {
        out_color = base_color;
        return;
    }

    vec3 normal = normalize(vertex_normal);
    vec3 view_direction =
        normalize(vertex_camera_position - vertex_world_position);
    vec3 light_direction;
    float light_attenuation = 1.0;
    if (light.direction_and_type.w < 0.5) {
        light_direction = normalize(light.direction_and_type.xyz);
    } else {
        vec3 to_light = light.position.xyz - vertex_world_position;
        float distance_squared = max(dot(to_light, to_light), 0.0001);
        light_direction = to_light / sqrt(distance_squared);
        float distance_from_light = sqrt(distance_squared);
        light_attenuation =
            1.0 / (1.0 + 0.09 * distance_from_light +
                   0.032 * distance_squared);
    }
    vec3 halfway_direction = normalize(view_direction + light_direction);
    float metallic = clamp(vertex_metallic, 0.0, 1.0);
    float roughness = clamp(vertex_roughness, 0.04, 1.0);
    float normal_light = max(dot(normal, light_direction), 0.0);
    float normal_view = max(dot(normal, view_direction), 0.001);

    vec3 f0 = mix(vec3(0.04), base_color.rgb, metallic);
    vec3 fresnel = FresnelSchlick(
        max(dot(halfway_direction, view_direction), 0.0), f0);
    float distribution = DistributionGGX(
        normal, halfway_direction, roughness);
    float geometry = GeometrySchlickGGX(normal_view, roughness) *
        GeometrySchlickGGX(max(normal_light, 0.001), roughness);
    vec3 specular = distribution * geometry * fresnel /
        max(4.0 * normal_view * max(normal_light, 0.001), 0.001);
    specular *= 0.45;

    vec3 diffuse_weight = (1.0 - fresnel) * (1.0 - metallic);
    vec3 ambient = 0.18 * base_color.rgb * (1.0 - metallic);
    vec3 direct_light = light.color_and_intensity.rgb *
        light.color_and_intensity.a * PI * light_attenuation *
        (diffuse_weight * base_color.rgb / PI + specular) * normal_light;
    vec3 shaded = ambient + direct_light;
    vec3 tone_mapped = 1.0 - exp(-shaded);
    out_color = vec4(tone_mapped, base_color.a);
}
