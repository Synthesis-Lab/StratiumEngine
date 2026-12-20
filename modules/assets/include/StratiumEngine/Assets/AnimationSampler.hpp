#pragma once

#include "StratiumEngine/Assets/ModelAsset.hpp"

#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace Stratium::Assets {

    struct ModelPose {
        std::vector<glm::vec3> node_translations;
        std::vector<glm::quat> node_rotations;
        std::vector<glm::vec3> node_scales;
        std::vector<std::uint8_t> node_uses_matrix;
        std::vector<glm::mat4> node_local_matrices;
        std::vector<glm::mat4> node_world_matrices;
        std::vector<std::vector<float>> node_morph_weights;
    };

    bool BuildModelPose(
        const ModelAsset& model, ModelPose& pose, std::string& error);
    bool SampleModelAnimation(
        const ModelAsset& model, std::uint32_t animation_index,
        float time_seconds, ModelPose& pose, std::string& error);
    bool BuildSkinPalette(
        const ModelAsset& model, std::uint32_t skin_index,
        std::uint32_t mesh_node_index, const ModelPose& pose,
        std::vector<glm::mat4>& joint_palette, std::string& error);
    bool DeformModelPrimitive(
        const ModelPrimitive& primitive,
        std::span<const float> morph_weights,
        std::span<const glm::mat4> joint_palette,
        std::vector<ModelVertex>& deformed_vertices,
        std::string& error);

} // namespace Stratium::Assets
