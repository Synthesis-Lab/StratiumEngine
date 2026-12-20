#include "StratiumEngine/Runtime/RuntimeHost.hpp"

#include "StratiumEngine/Graphics/MeshRender.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

    void Check(bool condition, const std::string& message)
    {
        if (!condition) {
            throw std::runtime_error(message);
        }
    }

    struct BufferView {
        std::uint32_t offset = 0;
        std::uint32_t length = 0;
    };

    template <typename T, std::size_t Size>
    void AppendArray(
        std::vector<std::byte>& destination,
        const std::array<T, Size>& values,
        std::vector<BufferView>& views)
    {
        while (destination.size() % 4 != 0) {
            destination.push_back(std::byte{0});
        }
        BufferView view;
        view.offset = static_cast<std::uint32_t>(destination.size());
        const auto bytes = std::as_bytes(std::span{values});
        view.length = static_cast<std::uint32_t>(bytes.size());
        destination.insert(destination.end(), bytes.begin(), bytes.end());
        views.push_back(view);
    }

    std::string MakeModelJson(
        std::size_t buffer_size, const std::vector<BufferView>& views)
    {
        std::ostringstream json;
        json << "{\"asset\":{\"version\":\"2.0\"},"
             << "\"buffers\":[{\"uri\":\"animated.bin\",\"byteLength\":"
             << buffer_size << "}],\"bufferViews\":[";
        for (std::size_t index = 0; index < views.size(); ++index) {
            if (index != 0) {
                json << ',';
            }
            json << "{\"buffer\":0,\"byteOffset\":" << views[index].offset
                 << ",\"byteLength\":" << views[index].length << '}';
        }
        json << "],\"accessors\":["
             << "{\"bufferView\":0,\"componentType\":5126,\"count\":3,"
                "\"type\":\"VEC3\",\"min\":[0,0,0],\"max\":[1,1,0]},"
             << "{\"bufferView\":1,\"componentType\":5121,\"count\":3,\"type\":\"VEC4\"},"
             << "{\"bufferView\":2,\"componentType\":5126,\"count\":3,\"type\":\"VEC4\"},"
             << "{\"bufferView\":3,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
             << "{\"bufferView\":4,\"componentType\":5126,\"count\":1,\"type\":\"MAT4\"},"
             << "{\"bufferView\":5,\"componentType\":5126,\"count\":2,\"type\":\"SCALAR\",\"min\":[0],\"max\":[1]},"
             << "{\"bufferView\":6,\"componentType\":5126,\"count\":2,\"type\":\"VEC3\"},"
             << "{\"bufferView\":7,\"componentType\":5126,\"count\":2,\"type\":\"SCALAR\"}],"
             << "\"meshes\":[{\"name\":\"AnimatedMesh\","
                "\"primitives\":[{\"attributes\":{\"POSITION\":0,"
                "\"JOINTS_0\":1,\"WEIGHTS_0\":2},\"targets\":[{\"POSITION\":3}]}]}],"
             << "\"nodes\":[{\"name\":\"AnimatedMeshNode\",\"mesh\":0,"
                "\"skin\":0,\"children\":[1]},"
                "{\"name\":\"AnimatedJoint\"}],"
             << "\"skins\":[{\"joints\":[1],\"inverseBindMatrices\":4}],"
             << "\"scenes\":[{\"nodes\":[0]}],\"scene\":0,"
                "\"animations\":[{\"name\":\"MorphAndSkin\","
                "\"samplers\":[{\"input\":5,\"output\":6},"
                "{\"input\":5,\"output\":7}],"
                "\"channels\":[{\"sampler\":0,\"target\":{\"node\":1,"
                "\"path\":\"translation\"}},{\"sampler\":1,"
                "\"target\":{\"node\":0,\"path\":\"weights\"}}]}]}";
        return json.str();
    }

    std::optional<Stratium::Graphics::MeshHandle> FindModelMesh(
        Stratium::World& world)
    {
        std::optional<Stratium::Graphics::MeshHandle> result;
        world.GetRegistry().Each<Stratium::Graphics::MeshRender>(
            [&result](Stratium::ECS::Entity,
                      Stratium::Graphics::MeshRender& render) {
                if (!result) {
                    result = render.mesh;
                }
            });
        return result;
    }

    void WriteFile(
        const std::filesystem::path& path, std::span<const std::byte> bytes)
    {
        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes.data()),
            static_cast<std::streamsize>(bytes.size()));
        Check(static_cast<bool>(file), "Could not write GPU model test fixture.");
    }

    void WriteTextFile(const std::filesystem::path& path, std::string_view text)
    {
        std::ofstream file(path, std::ios::binary);
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
        Check(static_cast<bool>(file), "Could not write Runtime main.lua fixture.");
    }

    void TestLuaRuntimeModelAnimationUploads()
    {
        const auto temporary_project = std::filesystem::temp_directory_path() /
            ("StratiumRuntimeModelGpu-" + std::to_string(
                std::chrono::steady_clock::now().time_since_epoch().count()));
        const auto model_directory = temporary_project / "assets" / "models";
        std::filesystem::create_directories(model_directory);

        std::vector<std::byte> binary;
        std::vector<BufferView> views;
        AppendArray(binary, std::array<float, 9>{
            0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}, views);
        AppendArray(binary, std::array<std::uint8_t, 12>{
            0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, views);
        AppendArray(binary, std::array<float, 12>{
            1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f,
            1.0f, 0.0f, 0.0f, 0.0f}, views);
        AppendArray(binary, std::array<float, 9>{
            0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f}, views);
        AppendArray(binary, std::array<float, 16>{
            1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f}, views);
        AppendArray(binary, std::array<float, 2>{0.0f, 1.0f}, views);
        AppendArray(binary, std::array<float, 6>{
            0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}, views);
        AppendArray(binary, std::array<float, 2>{0.0f, 1.0f}, views);
        WriteFile(model_directory / "animated.bin", binary);
        WriteTextFile(model_directory / "animated.gltf",
            MakeModelJson(binary.size(), views));
        WriteTextFile(temporary_project / "main.lua", R"lua(
local Stratium = require("stratium")
local root
function init()
    local ok, err = Stratium.Scene.set_mode("3d")
    assert(ok, err)
    root = Stratium.Entity.create("Animated Model Root")
    local model, model_error =
        Stratium.Assets.load_model("assets/models/animated.gltf")
    assert(model ~= nil, model_error)
    ok, err = Stratium.Graphics.create_model(root, model.handle)
    assert(ok, err)
    ok, err = Stratium.Graphics.play_animation(root, 1, false)
    assert(ok, err)
end
function update(dt)
end
function draw()
end
function quit()
end
)lua");

        Stratium::Runtime::Host host;
        Stratium::Runtime::HostConfig config;
        config.project_root = temporary_project;
        config.frame_limit = 1;
        config.renderer.window_title = "Stratium Runtime model GPU test";
        config.renderer.window_width = 640;
        config.renderer.window_height = 480;
        Check(host.Initialize(config),
            "Runtime model GPU initialization failed: " + host.GetLastError());

        auto& world = host.GetEngine().GetWorld();
        const auto initial_mesh = FindModelMesh(world);
        Check(initial_mesh.has_value() &&
                  host.GetEngine().GetRenderer().IsMeshValid(*initial_mesh),
            "Lua Runtime should upload a model mesh during init.");
        Check(host.GetScriptEngine().UpdateApplication(0.5f),
            "Lua Runtime animation update failed: " +
                host.GetScriptEngine().GetLastError());
        Check(world.UpdateTransforms(),
            "Runtime model transforms should update after animation sampling.");
        const auto updated_mesh = FindModelMesh(world);
        Check(updated_mesh.has_value() &&
                  (updated_mesh->index != initial_mesh->index ||
                   updated_mesh->generation != initial_mesh->generation) &&
                  host.GetEngine().GetRenderer().IsMeshValid(*updated_mesh) &&
                  !host.GetEngine().GetRenderer().IsMeshValid(*initial_mesh),
            "Skin/morph animation should replace the uploaded GPU mesh safely.");

        bool animated_joint_found = false;
        for (const auto entity : world.GetRegistry().GetAliveEntities()) {
            if (world.GetEntityName(entity) == "AnimatedJoint") {
                const auto* transform = world.TryGetTransform(entity);
                animated_joint_found = transform != nullptr &&
                    transform->GetLocalPosition().y > 0.49f &&
                    transform->GetLocalPosition().y < 0.51f;
            }
        }
        Check(animated_joint_found,
            "Lua animation should update the joint node Transform.");
        Check(host.Run(),
            "Runtime should render the animated model frame: " +
                host.GetLastError());
        Check(host.Shutdown(),
            "Runtime model and GPU resources should shut down cleanly: " +
                host.GetLastError());
        Check(!host.GetEngine().IsInitialized(),
            "Runtime should shut down its Engine after the GPU model test.");

        std::error_code cleanup_error;
        std::filesystem::remove_all(temporary_project, cleanup_error);
        Check(!cleanup_error,
            "Temporary Runtime model GPU project should be removed.");
    }

} // namespace

int main()
{
    try {
        TestLuaRuntimeModelAnimationUploads();
    } catch (const std::exception& exception) {
        std::cerr << "Runtime model GPU test failed: " << exception.what() << '\n';
        return EXIT_FAILURE;
    }
    std::cout << "Lua Runtime model animation GPU integration test passed.\n";
    return EXIT_SUCCESS;
}
