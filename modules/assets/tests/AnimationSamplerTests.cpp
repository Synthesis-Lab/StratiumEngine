#include "StratiumEngine/Assets/AnimationSampler.hpp"

#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    bool Near(float left, float right, float epsilon = 1.0e-4f)
    {
        return std::abs(left - right) <= epsilon;
    }

    Stratium::Assets::ModelAsset MakeSkinnedMorphModel()
    {
        using namespace Stratium::Assets;
        ModelAsset model;
        ModelPrimitive primitive;
        ModelVertex vertex;
        vertex.position = {1.0f, 0.0f, 0.0f};
        vertex.normal = {0.0f, 0.0f, 1.0f};
        vertex.weights[0] = 1.0f;
        primitive.vertices.push_back(vertex);
        ModelMorphTarget morph;
        morph.position_deltas.push_back({0.0f, 0.0f, 2.0f});
        morph.normal_deltas.push_back({0.0f, 1.0f, 0.0f});
        primitive.morph_targets.push_back(std::move(morph));
        model.primitives.push_back(std::move(primitive));

        model.nodes.resize(2);
        model.nodes[0].translation = {0.0f, 0.0f, 0.0f};
        model.nodes[1].children = {0};
        model.nodes[1].translation = {0.0f, 3.0f, 0.0f};
        model.nodes[1].primitives = {0};
        model.nodes[1].morph_weights = {0.5f};

        ModelSkin skin;
        skin.joints = {0};
        skin.inverse_bind_matrices.push_back({
            1.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 1.0f, 0.0f,
            0.0f, 0.0f, 0.0f, 1.0f});
        model.skins.push_back(std::move(skin));

        ModelAnimation animation;
        ModelAnimationSampler translation;
        translation.input_times = {0.0f, 1.0f};
        translation.output_values = {0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f};
        translation.output_components = 3;
        animation.samplers.push_back(std::move(translation));
        ModelAnimationSampler weights;
        weights.input_times = {0.0f, 1.0f};
        weights.output_values = {0.5f, 1.0f};
        weights.output_components = 1;
        weights.interpolation = AnimationInterpolation::Step;
        animation.samplers.push_back(std::move(weights));
        animation.channels.push_back({0, 0, AnimationTargetPath::Translation});
        animation.channels.push_back({1, 1, AnimationTargetPath::Weights});
        model.animations.push_back(std::move(animation));
        return model;
    }

    void TestPosePaletteAndMorphSkinDeformation()
    {
        using namespace Stratium::Assets;
        const auto model = MakeSkinnedMorphModel();
        ModelPose pose;
        std::string error;
        Check(SampleModelAnimation(model, 0, 0.5f, pose, error),
            "linear translation and step morph animation should sample");
        Check(Near(pose.node_translations[0].x, 1.0f) &&
                  Near(pose.node_world_matrices[0][3].x, 1.0f) &&
                  Near(pose.node_world_matrices[0][3].y, 3.0f) &&
                  Near(pose.node_morph_weights[1][0], 0.5f),
            "sampled local/world transforms and morph weights should match the clip");

        std::vector<glm::mat4> palette;
        Check(BuildSkinPalette(model, 0, 1, pose, palette, error) &&
                  palette.size() == 1 && Near(palette[0][3].x, 1.0f) &&
                  Near(palette[0][3].y, 0.0f),
            "joint palette should be relative to the skinned mesh node");
        std::vector<ModelVertex> vertices;
        Check(DeformModelPrimitive(
                  model.primitives[0], pose.node_morph_weights[1],
                  palette, vertices, error),
            "morph and skin deformation should produce CPU vertices");
        Check(vertices.size() == 1 && Near(vertices[0].position.x, 2.0f) &&
                  Near(vertices[0].position.y, 0.0f) &&
                  Near(vertices[0].position.z, 1.0f) &&
                  Near(glm::length(vertices[0].normal), 1.0f),
            "morph deltas should be applied before weighted joint transforms");

        Check(SampleModelAnimation(model, 0, 1.0f, pose, error) &&
                  Near(pose.node_morph_weights[1][0], 1.0f),
            "step interpolation should select the key at its exact timestamp");
        Check(!SampleModelAnimation(model, 4, 0.0f, pose, error) &&
                  !error.empty(),
            "invalid animation indices should return an explicit error");
    }

    void TestQuaternionAndCubicInterpolation()
    {
        using namespace Stratium::Assets;
        ModelAsset model;
        model.nodes.resize(1);
        ModelAnimation animation;

        ModelAnimationSampler rotation;
        rotation.input_times = {0.0f, 2.0f};
        rotation.output_values = {
            0.0f, 0.0f, 0.0f, 1.0f,
            0.0f, 0.0f, 1.0f, 0.0f};
        rotation.output_components = 4;
        animation.samplers.push_back(std::move(rotation));
        animation.channels.push_back({0, 0, AnimationTargetPath::Rotation});

        ModelAnimationSampler cubic;
        cubic.input_times = {0.0f, 2.0f};
        cubic.output_values = {
            0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
            1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 0.0f};
        cubic.output_components = 3;
        cubic.interpolation = AnimationInterpolation::CubicSpline;
        animation.samplers.push_back(std::move(cubic));
        animation.channels.push_back({1, 1, AnimationTargetPath::Translation});
        model.nodes.push_back({});
        model.animations.push_back(std::move(animation));

        ModelPose pose;
        std::string error;
        Check(SampleModelAnimation(model, 0, 1.0f, pose, error),
            "rotation and cubic channels should sample");
        Check(Near(pose.node_rotations[0].z, std::sqrt(0.5f)) &&
                  Near(pose.node_rotations[0].w, std::sqrt(0.5f)) &&
                  Near(pose.node_translations[1].x, 1.25f),
            "rotation should use normalized slerp and cubic values Hermite interpolation");

        model.animations[0].samplers[1].input_times = {0.0f, 0.0f};
        Check(!SampleModelAnimation(model, 0, 1.0f, pose, error) &&
                  error.find("strictly increasing") != std::string::npos,
            "duplicate key times should fail with an explicit sampler error");
    }

    void TestInvalidNodeHierarchyFails()
    {
        using namespace Stratium::Assets;
        ModelAsset model;
        model.nodes.resize(2);
        model.nodes[0].children = {1};
        model.nodes[1].children = {0};
        ModelPose pose;
        std::string error;
        Check(!BuildModelPose(model, pose, error) && !error.empty(),
            "cyclic model node hierarchies should be rejected");
    }

} // namespace

int main()
{
    TestPosePaletteAndMorphSkinDeformation();
    TestQuaternionAndCubicInterpolation();
    TestInvalidNodeHierarchyFails();
    std::cout << "Animation sampler tests passed.\n";
    return EXIT_SUCCESS;
}
