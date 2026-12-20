#pragma once

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Stratium::Assets {

    inline constexpr std::uint32_t InvalidModelIndex = UINT32_MAX;

    struct ModelVertex {
        glm::vec3 position{0.0f};
        glm::vec3 color{1.0f};
        glm::vec2 uv{0.0f};
        float alpha = 1.0f;
        float alpha_cutoff = 0.0f;
        glm::vec3 normal{0.0f, 0.0f, 1.0f};
        float metallic = 0.0f;
        float roughness = 1.0f;
        float lighting_enabled = 0.0f;
        glm::vec4 tangent{1.0f, 0.0f, 0.0f, 1.0f};
        glm::vec4 color0{1.0f};
        std::array<glm::vec2, 8> texcoords{};
        std::array<std::uint32_t, 8> joints{};
        std::array<float, 8> weights{};
    };

    struct TextureReference {
        std::string uri;
        std::string mime_type;
        std::vector<std::byte> encoded_bytes;
        int mag_filter = -1;
        int min_filter = -1;
        int wrap_s = 10497;
        int wrap_t = 10497;
    };

    enum class ModelAlphaMode {
        Opaque,
        Mask,
        Blend
    };

    enum class ModelPrimitiveMode {
        Points,
        Lines,
        LineLoop,
        LineStrip,
        Triangles,
        TriangleStrip,
        TriangleFan
    };

    struct ModelMaterial {
        std::string name;
        glm::vec4 base_color_factor{1.0f};
        glm::vec3 ambient_factor{0.0f};
        glm::vec3 specular_factor{0.0f};
        glm::vec3 emissive_factor{0.0f};
        glm::vec3 transmission_filter{1.0f};
        float opacity = 1.0f;
        float shininess = 0.0f;
        float index_of_refraction = 1.0f;
        float sharpness = 0.0f;
        int illumination_model = 0;
        float metallic_factor = 0.0f;
        float roughness_factor = 1.0f;
        std::uint32_t base_color_texture = InvalidModelIndex;
        std::uint32_t metallic_roughness_texture = InvalidModelIndex;
        std::uint32_t normal_texture = InvalidModelIndex;
        std::uint32_t occlusion_texture = InvalidModelIndex;
        std::uint32_t emissive_texture = InvalidModelIndex;
        bool alpha_blended = false;
        std::uint32_t base_color_texcoord = 0;
        std::uint32_t metallic_roughness_texcoord = 0;
        std::uint32_t normal_texcoord = 0;
        std::uint32_t occlusion_texcoord = 0;
        std::uint32_t emissive_texcoord = 0;
        float normal_scale = 1.0f;
        float occlusion_strength = 1.0f;
        float alpha_cutoff = 0.5f;
        ModelAlphaMode alpha_mode = ModelAlphaMode::Opaque;
        bool double_sided = false;
    };

    struct ModelMorphTarget {
        std::vector<glm::vec3> position_deltas;
        std::vector<glm::vec3> normal_deltas;
        std::vector<glm::vec3> tangent_deltas;
    };

    enum class AnimationInterpolation {
        Linear,
        Step,
        CubicSpline
    };

    enum class AnimationTargetPath {
        Translation,
        Rotation,
        Scale,
        Weights
    };

    struct ModelAnimationSampler {
        std::vector<float> input_times;
        std::vector<float> output_values;
        std::uint32_t output_components = 0;
        AnimationInterpolation interpolation = AnimationInterpolation::Linear;
    };

    struct ModelAnimationChannel {
        std::uint32_t sampler_index = InvalidModelIndex;
        std::uint32_t node_index = InvalidModelIndex;
        AnimationTargetPath target_path = AnimationTargetPath::Translation;
    };

    struct ModelAnimation {
        std::string name;
        std::vector<ModelAnimationSampler> samplers;
        std::vector<ModelAnimationChannel> channels;
    };

    struct ModelSkin {
        std::string name;
        std::uint32_t skeleton_node = InvalidModelIndex;
        std::vector<std::uint32_t> joints;
        std::vector<std::array<float, 16>> inverse_bind_matrices;
    };

    struct ModelPrimitive {
        std::string name;
        std::string asset_id;
        std::string material_name;
        std::vector<ModelVertex> vertices;
        std::vector<std::uint32_t> indices;
        std::vector<ModelMorphTarget> morph_targets;
        std::uint32_t material_index = InvalidModelIndex;
        bool alpha_blended = false;
        ModelPrimitiveMode mode = ModelPrimitiveMode::Triangles;
        std::vector<std::string> morph_target_names;
        std::uint8_t texcoord_set_mask = 0;
    };

    struct ModelNode {
        std::string name;
        std::vector<std::uint32_t> children;
        std::vector<std::uint32_t> primitives;
        std::vector<float> morph_weights;
        std::uint32_t skin_index = InvalidModelIndex;
        std::array<float, 3> translation{0.0f, 0.0f, 0.0f};
        std::array<float, 4> rotation{0.0f, 0.0f, 0.0f, 1.0f};
        std::array<float, 3> scale{1.0f, 1.0f, 1.0f};
        std::array<float, 16> local_matrix{
            1.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 1.0f, 0.0f,
            0.0f, 0.0f, 0.0f, 1.0f};
        std::uint32_t mesh_index = InvalidModelIndex;
        bool uses_matrix = false;
    };

    struct ModelScene {
        std::string name;
        std::vector<std::uint32_t> root_nodes;
    };

    struct ModelAsset {
        std::vector<ModelPrimitive> primitives;
        std::vector<ModelMaterial> materials;
        std::vector<TextureReference> textures;
        std::vector<ModelNode> nodes;
        std::vector<ModelScene> scenes;
        std::vector<ModelSkin> skins;
        std::vector<ModelAnimation> animations;
        std::uint32_t default_scene_index = InvalidModelIndex;
    };

} // namespace Stratium::Assets