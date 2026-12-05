#include "StratiumEngine/Core/SceneSerializer.hpp"
#include "StratiumEngine/Graphics/MeshRender.hpp"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

namespace {

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void TestSceneRoundTripAndHierarchy()
    {
        Stratium::World source;
        const auto parent = source.CreateEntity("Root \"A\"");
        const auto child = source.CreateEntity("Child");
        auto& parent_transform = source.AddTransform(parent);
        parent_transform.SetLocalPosition({2.5f, -1.0f, 4.0f});
        parent_transform.SetLocalScale({2.0f, 1.0f, 0.5f});
        auto& child_transform = source.AddTransform(child);
        child_transform.SetLocalPosition({1.0f, 2.0f, 3.0f});
        child_transform.SetLocalRotation(glm::angleAxis(
            0.4f, glm::vec3{0.0f, 1.0f, 0.0f}));
        Check(source.SetParent(child, parent), "source hierarchy should be valid");

        std::string serialized;
        std::string error;
        Check(Stratium::SceneSerializer::Serialize(source, serialized, error),
            "valid World should serialize");
        Check(serialized.find("STRATIUM_SCENE 1") == 0,
            "scene file should contain the format identifier and version");

        Stratium::World target;
        target.CreateEntity("Existing");
        Check(Stratium::SceneSerializer::Deserialize(target, serialized, error),
            "valid scene should deserialize");
        Check(target.EntityCount() == 2, "loading should replace the existing World");
        const auto loaded_entities = target.GetRegistry().GetAliveEntities();
        Check(loaded_entities.size() == 2, "both serialized entities should be restored");

        Stratium::ECS::Entity loaded_parent{};
        Stratium::ECS::Entity loaded_child{};
        for (const auto entity : loaded_entities) {
            const auto name = target.GetEntityName(entity);
            if (name == "Root \"A\"") {
                loaded_parent = entity;
            } else if (name == "Child") {
                loaded_child = entity;
            }
        }
        Check(loaded_parent && loaded_child, "names including escaped quotes should round-trip");
        Check(target.TryGetTransform(loaded_child)->GetParent() == loaded_parent,
            "parent-child relationships should round-trip");
        const auto& actual = *target.TryGetTransform(loaded_parent);
        Check(glm::length(actual.GetLocalPosition() - glm::vec3{2.5f, -1.0f, 4.0f}) < 0.0001f,
            "local position should round-trip");
        Check(glm::length(actual.GetLocalScale() - glm::vec3{2.0f, 1.0f, 0.5f}) < 0.0001f,
            "local scale should round-trip");
    }

    void TestInvalidScenesDoNotReplaceWorld()
    {
        Stratium::World world;
        const auto original = world.CreateEntity("Keep");
        world.AddTransform(original);
        std::string error;

        Check(!Stratium::SceneSerializer::Deserialize(
                world, "STRATIUM_SCENE 99\nentities 0\n", error),
            "unsupported scene version should fail");
        Check(!error.empty(), "unsupported scene version should report an error");
        Check(world.EntityCount() == 1 && world.GetEntityName(original) == "Keep",
            "invalid scene must not replace the current World");

        const std::string cyclic =
            "STRATIUM_SCENE 1\nentities 2\n"
            "entity 0 \"A\" 0 0 0 0 0 0 1 1 1 1 1\n"
            "entity 1 \"B\" 0 0 0 0 0 0 1 1 1 1 0\n";
        Check(!Stratium::SceneSerializer::Deserialize(world, cyclic, error),
            "cyclic transform hierarchy should fail");
        Check(error.find("cycle") != std::string::npos,
            "cyclic hierarchy should explain the failure");
        Check(world.EntityCount() == 1 && world.GetEntityName(original) == "Keep",
            "invalid hierarchy must not replace the current World");

        Check(!Stratium::SceneSerializer::Deserialize(
                world,
                "STRATIUM_SCENE 1\nentities 1\n"
                "entity 0 \"Bad\" nan 0 0 0 0 0 1 1 1 1 -1\n",
                error),
            "non-finite Transform values should fail");
        Check(world.EntityCount() == 1, "malformed values must preserve the World");
    }

    void TestUnsupportedComponentsAreExplicit()
    {
        Stratium::World world;
        const auto entity = world.CreateEntity("Renderable");
        world.AddTransform(entity);
        world.GetRegistry().Emplace<Stratium::Graphics::MeshRender>(
            entity, Stratium::Graphics::MeshRender{});
        std::string serialized;
        std::string error;
        Check(!Stratium::SceneSerializer::Serialize(world, serialized, error),
            "scene v1 must reject non-serializable GPU handles");
        Check(error.find("GPU mesh") != std::string::npos,
            "unsupported components should be named in the error");

        Stratium::World custom_world;
        const auto custom_entity = custom_world.CreateEntity("Custom");
        custom_world.AddTransform(custom_entity);
        custom_world.GetRegistry().Emplace<int>(custom_entity, 42);
        Check(!Stratium::SceneSerializer::Serialize(custom_world, serialized, error),
            "unknown ECS component pools must not be silently omitted");
        Check(error.find("custom ECS") != std::string::npos,
            "unsupported custom components should produce an explicit error");
    }

    void TestSaveAndLoadFiles()
    {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto path = std::filesystem::temp_directory_path() /
            ("StratiumScene-" + std::to_string(stamp) + ".scene");
        Stratium::World source;
        const auto entity = source.CreateEntity("File round-trip");
        source.AddTransform(entity).SetLocalPosition({1.0f, 2.0f, 3.0f});
        std::string error;
        Check(Stratium::SceneSerializer::Save(source, path, error),
            "scene should save to a file");
        source.TryGetTransform(entity)->SetLocalPosition({4.0f, 5.0f, 6.0f});
        Check(Stratium::SceneSerializer::Save(source, path, error),
            "saving over an existing scene file should replace it");

        Stratium::World target;
        Check(Stratium::SceneSerializer::Load(target, path, error),
            "scene should load from a file");
        Check(target.EntityCount() == 1, "loaded file should recreate its entities");
        const auto loaded_entity = target.GetRegistry().GetAliveEntities().front();
        Check(target.GetEntityName(loaded_entity) == "File round-trip",
            "scene file should preserve entity names");
        Check(glm::length(
                target.TryGetTransform(loaded_entity)->GetLocalPosition() -
                glm::vec3{4.0f, 5.0f, 6.0f}) < 0.0001f,
            "replaced scene file should preserve the latest Transform values");
        std::error_code remove_error;
        std::filesystem::remove(path, remove_error);
        Check(!remove_error, "temporary scene file should be removed");
    }

} // namespace

int main()
{
    TestSceneRoundTripAndHierarchy();
    TestInvalidScenesDoNotReplaceWorld();
    TestUnsupportedComponentsAreExplicit();
    TestSaveAndLoadFiles();
    std::cout << "Scene serializer tests passed.\n";
    return EXIT_SUCCESS;
}
