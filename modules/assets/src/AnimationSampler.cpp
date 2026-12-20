#include "StratiumEngine/Assets/AnimationSampler.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace Stratium::Assets {
    namespace {

        constexpr float MatrixDeterminantEpsilon = 1.0e-8f;

        glm::mat4 MakeNodeMatrix(const ModelPose& pose, std::size_t node_index)
        {
            if (pose.node_uses_matrix[node_index] != 0) {
                return pose.node_local_matrices[node_index];
            }
            return glm::translate(glm::mat4{1.0f}, pose.node_translations[node_index]) *
                glm::mat4_cast(pose.node_rotations[node_index]) *
                glm::scale(glm::mat4{1.0f}, pose.node_scales[node_index]);
        }

        bool RebuildMatrices(
            const ModelAsset& model, ModelPose& pose, std::string& error)
        {
            const auto node_count = model.nodes.size();
            std::vector<std::uint32_t> parents(node_count, InvalidModelIndex);
            for (std::size_t parent_index = 0; parent_index < node_count;
                 ++parent_index) {
                for (const auto child_index : model.nodes[parent_index].children) {
                    if (child_index >= node_count) {
                        error = "Model node references a child outside the asset.";
                        return false;
                    }
                    if (parents[child_index] != InvalidModelIndex) {
                        error = "Model node has more than one parent.";
                        return false;
                    }
                    parents[child_index] = static_cast<std::uint32_t>(parent_index);
                }
            }

            std::vector<std::uint8_t> states(node_count, 0);
            std::vector<std::pair<std::uint32_t, bool>> stack;
            for (std::size_t start = 0; start < node_count; ++start) {
                if (states[start] == 2 || parents[start] != InvalidModelIndex) {
                    continue;
                }
                stack.emplace_back(static_cast<std::uint32_t>(start), false);
                while (!stack.empty()) {
                    const auto [node_index, exiting] = stack.back();
                    stack.pop_back();
                    if (exiting) {
                        states[node_index] = 2;
                        continue;
                    }
                    if (states[node_index] == 2) {
                        continue;
                    }
                    if (states[node_index] == 1) {
                        error = "Model node hierarchy contains a cycle.";
                        return false;
                    }
                    states[node_index] = 1;
                    pose.node_local_matrices[node_index] =
                        MakeNodeMatrix(pose, node_index);
                    const auto parent_index = parents[node_index];
                    if (parent_index != InvalidModelIndex) {
                        if (states[parent_index] == 0) {
                            error = "Model node hierarchy contains a cycle.";
                            return false;
                        }
                        pose.node_world_matrices[node_index] =
                            pose.node_world_matrices[parent_index] *
                            pose.node_local_matrices[node_index];
                    } else {
                        pose.node_world_matrices[node_index] =
                            pose.node_local_matrices[node_index];
                    }
                    stack.emplace_back(node_index, true);
                    const auto& children = model.nodes[node_index].children;
                    for (auto child = children.rbegin(); child != children.rend(); ++child) {
                        if (states[*child] == 1) {
                            error = "Model node hierarchy contains a cycle.";
                            return false;
                        }
                        stack.emplace_back(*child, false);
                    }
                }
            }
            if (std::any_of(states.begin(), states.end(),
                    [](std::uint8_t state) { return state != 2; })) {
                error = "Model node hierarchy contains a cycle.";
                return false;
            }
            return true;
        }

        bool SampleValues(
            const ModelAnimationSampler& sampler, std::size_t components,
            AnimationTargetPath target_path, float time_seconds,
            std::vector<float>& values, std::string& error)
        {
            if (sampler.input_times.empty() || components == 0 ||
                sampler.output_components != components) {
                error = "Animation sampler dimensions do not match its target.";
                return false;
            }
            const bool cubic =
                sampler.interpolation == AnimationInterpolation::CubicSpline;
            const std::size_t factor = cubic ? 3u : 1u;
            if (sampler.input_times.size() >
                    std::numeric_limits<std::size_t>::max() / components / factor ||
                sampler.output_values.size() !=
                    sampler.input_times.size() * components * factor) {
                error = "Animation sampler output size is inconsistent with its keys.";
                return false;
            }
            if (!std::all_of(sampler.input_times.begin(), sampler.input_times.end(),
                    [](float value) { return std::isfinite(value); }) ||
                !std::all_of(sampler.output_values.begin(), sampler.output_values.end(),
                    [](float value) { return std::isfinite(value); })) {
                error = "Animation sampler contains non-finite values.";
                return false;
            }
            for (std::size_t index = 1; index < sampler.input_times.size(); ++index) {
                if (sampler.input_times[index] <= sampler.input_times[index - 1]) {
                    error = "Animation sampler key times must be strictly increasing.";
                    return false;
                }
            }

            const auto value_at = [&](std::size_t key, std::size_t component) {
                const auto block = key * components * factor +
                    (cubic ? components : 0u);
                return sampler.output_values[block + component];
            };
            std::size_t left = 0;
            std::size_t right = 0;
            float interpolation = 0.0f;
            if (time_seconds <= sampler.input_times.front()) {
                right = left = 0;
            } else if (time_seconds >= sampler.input_times.back()) {
                right = left = sampler.input_times.size() - 1;
            } else {
                const auto upper = std::upper_bound(
                    sampler.input_times.begin(), sampler.input_times.end(),
                    time_seconds);
                right = static_cast<std::size_t>(
                    upper - sampler.input_times.begin());
                left = right - 1;
                const float interval =
                    sampler.input_times[right] - sampler.input_times[left];
                interpolation = (time_seconds - sampler.input_times[left]) / interval;
            }

            values.resize(components);
            if (left == right ||
                sampler.interpolation == AnimationInterpolation::Step) {
                for (std::size_t component = 0; component < components; ++component) {
                    values[component] = value_at(left, component);
                }
                return true;
            }
            if (cubic) {
                const float t2 = interpolation * interpolation;
                const float t3 = t2 * interpolation;
                const float interval =
                    sampler.input_times[right] - sampler.input_times[left];
                const auto left_base = left * components * 3u;
                const auto right_base = right * components * 3u;
                for (std::size_t component = 0; component < components; ++component) {
                    const float start_value =
                        sampler.output_values[left_base + components + component];
                    const float start_tangent =
                        sampler.output_values[left_base + 2u * components + component];
                    const float end_value =
                        sampler.output_values[right_base + components + component];
                    const float end_tangent =
                        sampler.output_values[right_base + component];
                    values[component] =
                        (2.0f * t3 - 3.0f * t2 + 1.0f) * start_value +
                        (t3 - 2.0f * t2 + interpolation) * interval * start_tangent +
                        (-2.0f * t3 + 3.0f * t2) * end_value +
                        (t3 - t2) * interval * end_tangent;
                }
            } else if (target_path == AnimationTargetPath::Rotation) {
                const glm::quat start{
                    value_at(left, 3), value_at(left, 0),
                    value_at(left, 1), value_at(left, 2)};
                const glm::quat end{
                    value_at(right, 3), value_at(right, 0),
                    value_at(right, 1), value_at(right, 2)};
                const float start_length = glm::length(start);
                const float end_length = glm::length(end);
                if (start_length <= MatrixDeterminantEpsilon ||
                    end_length <= MatrixDeterminantEpsilon) {
                    error = "Animation rotation contains a zero-length quaternion.";
                    return false;
                }
                const auto sampled = glm::normalize(glm::slerp(
                    start / start_length, end / end_length, interpolation));
                values = {sampled.x, sampled.y, sampled.z, sampled.w};
            } else {
                for (std::size_t component = 0; component < components; ++component) {
                    const float start = value_at(left, component);
                    const float end = value_at(right, component);
                    values[component] = start + (end - start) * interpolation;
                }
            }

            if (target_path == AnimationTargetPath::Rotation) {
                const glm::quat rotation{
                    values[3], values[0], values[1], values[2]};
                const float length = glm::length(rotation);
                if (length <= MatrixDeterminantEpsilon) {
                    error = "Animation rotation produced a zero-length quaternion.";
                    return false;
                }
                const auto normalized = glm::normalize(rotation);
                values = {normalized.x, normalized.y, normalized.z, normalized.w};
            }
            return true;
        }

    } // namespace

    bool BuildModelPose(
        const ModelAsset& model, ModelPose& pose, std::string& error)
    {
        error.clear();
        pose = {};
        const auto node_count = model.nodes.size();
        pose.node_translations.reserve(node_count);
        pose.node_rotations.reserve(node_count);
        pose.node_scales.reserve(node_count);
        pose.node_uses_matrix.reserve(node_count);
        pose.node_local_matrices.resize(node_count, glm::mat4{1.0f});
        pose.node_world_matrices.resize(node_count, glm::mat4{1.0f});
        pose.node_morph_weights.reserve(node_count);

        for (std::size_t node_index = 0; node_index < node_count; ++node_index) {
            const auto& node = model.nodes[node_index];
            pose.node_translations.emplace_back(
                node.translation[0], node.translation[1], node.translation[2]);
            const glm::quat rotation{
                node.rotation[3], node.rotation[0],
                node.rotation[1], node.rotation[2]};
            const float rotation_length = glm::length(rotation);
            if (!std::isfinite(rotation_length) ||
                rotation_length <= MatrixDeterminantEpsilon) {
                error = "Model node has an invalid rotation quaternion.";
                pose = {};
                return false;
            }
            pose.node_rotations.push_back(glm::normalize(rotation));
            pose.node_scales.emplace_back(node.scale[0], node.scale[1], node.scale[2]);
            pose.node_uses_matrix.push_back(node.uses_matrix ? 1u : 0u);
            if (node.uses_matrix) {
                pose.node_local_matrices[node_index] =
                    glm::make_mat4(node.local_matrix.data());
            }

            std::size_t morph_target_count = 0;
            for (const auto primitive_index : node.primitives) {
                if (primitive_index >= model.primitives.size()) {
                    error = "Model node references a primitive outside the asset.";
                    pose = {};
                    return false;
                }
                morph_target_count = std::max(
                    morph_target_count,
                    model.primitives[primitive_index].morph_targets.size());
            }
            auto weights = node.morph_weights;
            if (weights.empty()) {
                weights.resize(morph_target_count, 0.0f);
            } else if (weights.size() != morph_target_count) {
                error = "Model node morph weights do not match its primitive targets.";
                pose = {};
                return false;
            }
            if (!std::all_of(weights.begin(), weights.end(),
                    [](float value) { return std::isfinite(value); })) {
                error = "Model node contains non-finite morph weights.";
                pose = {};
                return false;
            }
            pose.node_morph_weights.push_back(std::move(weights));
        }
        if (!RebuildMatrices(model, pose, error)) {
            pose = {};
            return false;
        }
        return true;
    }

    bool SampleModelAnimation(
        const ModelAsset& model, std::uint32_t animation_index,
        float time_seconds, ModelPose& pose, std::string& error)
    {
        if (!BuildModelPose(model, pose, error)) {
            return false;
        }
        if (animation_index >= model.animations.size() ||
            !std::isfinite(time_seconds) || time_seconds < 0.0f) {
            error = "Animation index or sample time is invalid.";
            pose = {};
            return false;
        }
        const auto& animation = model.animations[animation_index];
        for (const auto& channel : animation.channels) {
            if (channel.node_index >= model.nodes.size() ||
                channel.sampler_index >= animation.samplers.size()) {
                error = "Animation channel references a node or sampler outside the asset.";
                pose = {};
                return false;
            }
            std::size_t components = 0;
            switch (channel.target_path) {
            case AnimationTargetPath::Translation:
            case AnimationTargetPath::Scale:
                components = 3;
                break;
            case AnimationTargetPath::Rotation:
                components = 4;
                break;
            case AnimationTargetPath::Weights:
                components = pose.node_morph_weights[channel.node_index].size();
                break;
            }
            if (components == 0) {
                error = "Animation weight channel targets a node without morph targets.";
                pose = {};
                return false;
            }
            std::vector<float> values;
            if (!SampleValues(
                    animation.samplers[channel.sampler_index], components,
                    channel.target_path, time_seconds, values, error)) {
                pose = {};
                return false;
            }
            switch (channel.target_path) {
            case AnimationTargetPath::Translation:
                pose.node_translations[channel.node_index] = {
                    values[0], values[1], values[2]};
                pose.node_uses_matrix[channel.node_index] = 0;
                break;
            case AnimationTargetPath::Scale:
                pose.node_scales[channel.node_index] = {
                    values[0], values[1], values[2]};
                pose.node_uses_matrix[channel.node_index] = 0;
                break;
            case AnimationTargetPath::Rotation:
                pose.node_rotations[channel.node_index] = glm::normalize(glm::quat{
                    values[3], values[0], values[1], values[2]});
                pose.node_uses_matrix[channel.node_index] = 0;
                break;
            case AnimationTargetPath::Weights:
                pose.node_morph_weights[channel.node_index] = std::move(values);
                break;
            }
        }
        if (!RebuildMatrices(model, pose, error)) {
            pose = {};
            return false;
        }
        return true;
    }

    bool BuildSkinPalette(
        const ModelAsset& model, std::uint32_t skin_index,
        std::uint32_t mesh_node_index, const ModelPose& pose,
        std::vector<glm::mat4>& joint_palette, std::string& error)
    {
        joint_palette.clear();
        error.clear();
        if (skin_index >= model.skins.size() ||
            mesh_node_index >= pose.node_world_matrices.size()) {
            error = "Skin or mesh node index is outside the evaluated model pose.";
            return false;
        }
        const auto& skin = model.skins[skin_index];
        if (skin.joints.size() != skin.inverse_bind_matrices.size()) {
            error = "Skin joint and inverse-bind matrix counts do not match.";
            return false;
        }
        const auto& mesh_world = pose.node_world_matrices[mesh_node_index];
        const float determinant = glm::determinant(mesh_world);
        if (!std::isfinite(determinant) ||
            std::abs(determinant) <= MatrixDeterminantEpsilon) {
            error = "Skinned mesh node world matrix is not invertible.";
            return false;
        }
        const auto inverse_mesh_world = glm::inverse(mesh_world);
        joint_palette.reserve(skin.joints.size());
        for (std::size_t index = 0; index < skin.joints.size(); ++index) {
            const auto joint_node = skin.joints[index];
            if (joint_node >= pose.node_world_matrices.size()) {
                error = "Skin joint references a node outside the evaluated pose.";
                joint_palette.clear();
                return false;
            }
            const auto inverse_bind = glm::make_mat4(
                skin.inverse_bind_matrices[index].data());
            joint_palette.push_back(
                inverse_mesh_world * pose.node_world_matrices[joint_node] *
                inverse_bind);
        }
        return true;
    }

    bool DeformModelPrimitive(
        const ModelPrimitive& primitive,
        std::span<const float> morph_weights,
        std::span<const glm::mat4> joint_palette,
        std::vector<ModelVertex>& deformed_vertices,
        std::string& error)
    {
        deformed_vertices.clear();
        error.clear();
        if (!morph_weights.empty() &&
            morph_weights.size() != primitive.morph_targets.size()) {
            error = "Morph weight count does not match the primitive targets.";
            return false;
        }
        for (const auto& target : primitive.morph_targets) {
            if ((!target.position_deltas.empty() &&
                 target.position_deltas.size() != primitive.vertices.size()) ||
                (!target.normal_deltas.empty() &&
                 target.normal_deltas.size() != primitive.vertices.size()) ||
                (!target.tangent_deltas.empty() &&
                 target.tangent_deltas.size() != primitive.vertices.size())) {
                error = "Morph target attribute count does not match primitive vertices.";
                return false;
            }
        }
        deformed_vertices = primitive.vertices;
        for (std::size_t vertex_index = 0;
             vertex_index < deformed_vertices.size(); ++vertex_index) {
            auto& vertex = deformed_vertices[vertex_index];
            for (std::size_t target_index = 0;
                 target_index < primitive.morph_targets.size(); ++target_index) {
                const float weight = morph_weights.empty()
                    ? 0.0f : morph_weights[target_index];
                if (!std::isfinite(weight)) {
                    error = "Morph weight is not finite.";
                    deformed_vertices.clear();
                    return false;
                }
                const auto& target = primitive.morph_targets[target_index];
                if (!target.position_deltas.empty()) {
                    vertex.position += target.position_deltas[vertex_index] * weight;
                }
                if (!target.normal_deltas.empty()) {
                    vertex.normal += target.normal_deltas[vertex_index] * weight;
                }
                if (!target.tangent_deltas.empty()) {
                    const glm::vec3 tangent{vertex.tangent};
                    vertex.tangent = glm::vec4{
                        tangent + target.tangent_deltas[vertex_index] * weight,
                        vertex.tangent.w};
                }
            }

            if (joint_palette.empty()) {
                continue;
            }
            float total_weight = 0.0f;
            for (const float weight : vertex.weights) {
                if (!std::isfinite(weight) || weight < 0.0f) {
                    error = "Joint weight must be finite and non-negative.";
                    deformed_vertices.clear();
                    return false;
                }
                total_weight += weight;
            }
            if (!std::isfinite(total_weight)) {
                error = "Joint weights exceed the supported numeric range.";
                deformed_vertices.clear();
                return false;
            }
            if (total_weight <= MatrixDeterminantEpsilon) {
                continue;
            }
            glm::vec3 skinned_position{0.0f};
            glm::vec3 skinned_normal{0.0f};
            glm::vec3 skinned_tangent{0.0f};
            for (std::size_t influence = 0; influence < vertex.weights.size();
                 ++influence) {
                const float weight = vertex.weights[influence] / total_weight;
                if (weight <= 0.0f) {
                    continue;
                }
                const auto joint_index = vertex.joints[influence];
                if (joint_index >= joint_palette.size()) {
                    error = "Vertex joint index is outside its skin palette.";
                    deformed_vertices.clear();
                    return false;
                }
                const auto& joint_matrix = joint_palette[joint_index];
                const glm::mat3 linear_matrix{joint_matrix};
                const float determinant = glm::determinant(linear_matrix);
                if (!std::isfinite(determinant) ||
                    std::abs(determinant) <= MatrixDeterminantEpsilon) {
                    error = "Joint matrix cannot transform vertex normals.";
                    deformed_vertices.clear();
                    return false;
                }
                const glm::mat3 normal_matrix =
                    glm::transpose(glm::inverse(linear_matrix));
                skinned_position += glm::vec3{
                    joint_matrix * glm::vec4{vertex.position, 1.0f}} * weight;
                skinned_normal += normal_matrix * vertex.normal * weight;
                skinned_tangent += normal_matrix *
                    glm::vec3{vertex.tangent} * weight;
            }
            vertex.position = skinned_position;
            if (glm::length(skinned_normal) > MatrixDeterminantEpsilon) {
                vertex.normal = glm::normalize(skinned_normal);
            }
            if (glm::length(skinned_tangent) > MatrixDeterminantEpsilon) {
                const float handedness = vertex.tangent.w;
                vertex.tangent = glm::vec4{
                    glm::normalize(skinned_tangent), handedness};
            }
        }
        return true;
    }

} // namespace Stratium::Assets
