#include "StratiumEngine/Core/Core.hpp"

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <string_view>
#include <vector>

namespace {

    struct RenderBody {
        Stratium::ECS::Entity entity;
        Stratium::Graphics::MeshHandle mesh;
        glm::vec3 scale;
    };

    struct DynamicBody {
        Stratium::ECS::Entity entity;
        float initial_y;
    };

    bool ParseFrameLimit(int argc, char** argv, std::uint32_t& frame_limit)
    {
        if (argc == 1) {
            return true;
        }
        if (argc != 2) {
            return false;
        }
        constexpr std::string_view prefix = "--frames=";
        const std::string_view argument{argv[1]};
        if (!argument.starts_with(prefix)) {
            return false;
        }
        const auto value = argument.substr(prefix.size());
        const auto result = std::from_chars(value.data(), value.data() + value.size(), frame_limit);
        return result.ec == std::errc{} && result.ptr == value.data() + value.size() &&
               frame_limit > 0;
    }

    std::array<Stratium::Graphics::Vertex3D, 36> MakeCube()
    {
        using Vertex = Stratium::Graphics::Vertex3D;
        const glm::vec3 front{0.95f, 0.34f, 0.20f};
        const glm::vec3 back{0.35f, 0.25f, 0.90f};
        const glm::vec3 left{0.20f, 0.75f, 0.55f};
        const glm::vec3 right{0.95f, 0.70f, 0.22f};
        const glm::vec3 top{0.30f, 0.62f, 0.98f};
        const glm::vec3 bottom{0.55f, 0.38f, 0.28f};

        return {{
            {{-0.5f, -0.5f,  0.5f}, front}, {{ 0.5f, -0.5f,  0.5f}, front},
            {{ 0.5f,  0.5f,  0.5f}, front}, {{-0.5f, -0.5f,  0.5f}, front},
            {{ 0.5f,  0.5f,  0.5f}, front}, {{-0.5f,  0.5f,  0.5f}, front},
            {{ 0.5f, -0.5f, -0.5f}, back}, {{-0.5f, -0.5f, -0.5f}, back},
            {{-0.5f,  0.5f, -0.5f}, back}, {{ 0.5f, -0.5f, -0.5f}, back},
            {{-0.5f,  0.5f, -0.5f}, back}, {{ 0.5f,  0.5f, -0.5f}, back},
            {{-0.5f, -0.5f, -0.5f}, left}, {{-0.5f, -0.5f,  0.5f}, left},
            {{-0.5f,  0.5f,  0.5f}, left}, {{-0.5f, -0.5f, -0.5f}, left},
            {{-0.5f,  0.5f,  0.5f}, left}, {{-0.5f,  0.5f, -0.5f}, left},
            {{ 0.5f, -0.5f,  0.5f}, right}, {{ 0.5f, -0.5f, -0.5f}, right},
            {{ 0.5f,  0.5f, -0.5f}, right}, {{ 0.5f, -0.5f,  0.5f}, right},
            {{ 0.5f,  0.5f, -0.5f}, right}, {{ 0.5f,  0.5f,  0.5f}, right},
            {{-0.5f,  0.5f,  0.5f}, top}, {{ 0.5f,  0.5f,  0.5f}, top},
            {{ 0.5f,  0.5f, -0.5f}, top}, {{-0.5f,  0.5f,  0.5f}, top},
            {{ 0.5f,  0.5f, -0.5f}, top}, {{-0.5f,  0.5f, -0.5f}, top},
            {{-0.5f, -0.5f, -0.5f}, bottom}, {{ 0.5f, -0.5f, -0.5f}, bottom},
            {{ 0.5f, -0.5f,  0.5f}, bottom}, {{-0.5f, -0.5f, -0.5f}, bottom},
            {{ 0.5f, -0.5f,  0.5f}, bottom}, {{-0.5f, -0.5f,  0.5f}, bottom}
        }};
    }

    std::vector<Stratium::Graphics::Vertex3D> MakeSphere()
    {
        constexpr std::uint32_t slices = 16;
        constexpr std::uint32_t stacks = 10;
        constexpr float pi = 3.14159265358979323846f;
        const glm::vec3 color{0.25f, 0.88f, 0.72f};
        std::vector<Stratium::Graphics::Vertex3D> vertices;
        vertices.reserve(slices * stacks * 6);

        const auto point = [pi](std::uint32_t slice, std::uint32_t stack) {
            const float longitude = 2.0f * pi * static_cast<float>(slice) /
                                    static_cast<float>(slices);
            const float latitude = pi * static_cast<float>(stack) /
                                   static_cast<float>(stacks);
            return glm::vec3{
                0.5f * std::sin(latitude) * std::cos(longitude),
                0.5f * std::cos(latitude),
                0.5f * std::sin(latitude) * std::sin(longitude)};
        };

        for (std::uint32_t stack = 0; stack < stacks; ++stack) {
            for (std::uint32_t slice = 0; slice < slices; ++slice) {
                const auto next_slice = (slice + 1) % slices;
                const auto top_left = point(slice, stack);
                const auto top_right = point(next_slice, stack);
                const auto bottom_left = point(slice, stack + 1);
                const auto bottom_right = point(next_slice, stack + 1);
                vertices.insert(vertices.end(), {
                    {top_left, color}, {bottom_left, color}, {bottom_right, color},
                    {top_left, color}, {bottom_right, color}, {top_right, color}
                });
            }
        }
        return vertices;
    }

    bool AddBody(
        Stratium::World& world,
        const Stratium::Physics::BodySettings& settings,
        Stratium::Graphics::MeshHandle mesh,
        const glm::vec3& visual_scale,
        std::vector<RenderBody>& render_bodies,
        std::vector<DynamicBody>& dynamic_bodies)
    {
        const auto entity = world.CreateEntity();
        auto& transform = world.AddTransform(entity);
        transform.SetLocalPosition(settings.position);
        transform.SetLocalRotation(settings.rotation);
        if (!world.AddRigidBody(entity, settings)) {
            std::cerr << "Could not create 3D body: " << world.GetLastError() << '\n';
            return false;
        }
        render_bodies.push_back({entity, mesh, visual_scale});
        if (settings.motion == Stratium::Physics::BodyMotion::Dynamic) {
            dynamic_bodies.push_back({entity, settings.position.y});
        }
        return true;
    }

    glm::mat4 MakeModelMatrix(const Stratium::Transform& transform, const glm::vec3& scale)
    {
        return glm::translate(glm::mat4{1.0f}, transform.GetLocalPosition()) *
               glm::mat4_cast(transform.GetLocalRotation()) *
               glm::scale(glm::mat4{1.0f}, scale);
    }

} // namespace

int main(int argc, char** argv)
{
    std::uint32_t frame_limit = 0;
    if (!ParseFrameLimit(argc, argv, frame_limit)) {
        std::cerr << "Usage: StratiumEngine.3D.Physics.Demo [--frames=<positive count>]\n";
        return 2;
    }

    Stratium::Engine engine;
    Stratium::Graphics::RendererConfig renderer_config;
    renderer_config.window_title = "Stratium Engine - Vulkan 3D Physics";
    renderer_config.window_width = 960;
    renderer_config.window_height = 540;
    renderer_config.clear_color = {0.025f, 0.035f, 0.065f, 1.0f};
    if (!engine.Initialize(renderer_config)) {
        std::cerr << "Engine initialization failed: " << engine.GetLastError() << '\n';
        return 1;
    }
    if (engine.GetRenderer().GetGPUDriverName() != "vulkan") {
        std::cerr << "The 3D physics demo requires SDL_GPU's Vulkan backend.\n";
        engine.Shutdown();
        return 1;
    }
    std::cout << "SDL_GPU driver: " << engine.GetRenderer().GetGPUDriverName() << '\n';

    const auto cube_vertices = MakeCube();
    const auto cube_mesh = engine.GetRenderer().CreateMesh(cube_vertices);
    const auto sphere_vertices = MakeSphere();
    const auto sphere_mesh = engine.GetRenderer().CreateMesh(sphere_vertices);
    if (!cube_mesh || !sphere_mesh) {
        std::cerr << "Could not create physics demo meshes: "
                  << engine.GetRenderer().GetLastError() << '\n';
        if (cube_mesh) {
            engine.GetRenderer().DestroyMesh(cube_mesh);
        }
        if (sphere_mesh) {
            engine.GetRenderer().DestroyMesh(sphere_mesh);
        }
        engine.Shutdown();
        return 1;
    }

    std::vector<RenderBody> render_bodies;
    std::vector<DynamicBody> dynamic_bodies;
    auto& world = engine.GetWorld();

    Stratium::Physics::BodySettings ground;
    ground.shape = Stratium::Physics::ShapeType::Box;
    ground.motion = Stratium::Physics::BodyMotion::Static;
    ground.position = {0.0f, -0.35f, 0.0f};
    ground.half_extents = {5.0f, 0.35f, 5.0f};
    ground.friction = 0.8f;
    bool scene_created = AddBody(
        world, ground, cube_mesh, ground.half_extents * 2.0f,
        render_bodies, dynamic_bodies);

    const std::array<glm::vec3, 3> box_positions = {
        glm::vec3{-0.45f, 0.65f, 0.0f},
        glm::vec3{0.15f, 1.8f, 0.0f},
        glm::vec3{0.75f, 2.95f, 0.0f}
    };
    for (const auto& position : box_positions) {
        Stratium::Physics::BodySettings box;
        box.shape = Stratium::Physics::ShapeType::Box;
        box.motion = Stratium::Physics::BodyMotion::Dynamic;
        box.position = position;
        box.half_extents = {0.5f, 0.5f, 0.5f};
        box.mass = 1.0f;
        box.friction = 0.55f;
        box.restitution = 0.05f;
        scene_created = scene_created && AddBody(
            world, box, cube_mesh, box.half_extents * 2.0f,
            render_bodies, dynamic_bodies);
    }

    Stratium::Physics::BodySettings sphere;
    sphere.shape = Stratium::Physics::ShapeType::Sphere;
    sphere.motion = Stratium::Physics::BodyMotion::Dynamic;
    sphere.position = {1.65f, 3.6f, 0.0f};
    sphere.radius = 0.55f;
    sphere.mass = 1.2f;
    sphere.friction = 0.35f;
    sphere.restitution = 0.25f;
    scene_created = scene_created && AddBody(
        world, sphere, sphere_mesh, glm::vec3{sphere.radius * 2.0f},
        render_bodies, dynamic_bodies);
    if (!scene_created) {
        engine.GetRenderer().DestroyMesh(sphere_mesh);
        engine.GetRenderer().DestroyMesh(cube_mesh);
        engine.Shutdown();
        return 1;
    }

    const glm::mat4 view = glm::lookAt(
        glm::vec3{8.0f, 6.0f, 10.0f},
        glm::vec3{0.0f, 1.0f, 0.0f},
        glm::vec3{0.0f, 1.0f, 0.0f});
    const glm::mat4 projection = glm::perspectiveRH_ZO(
        glm::radians(48.0f), 960.0f / 540.0f, 0.1f, 100.0f);

    std::uint32_t rendered_frames = 0;
    while (!engine.IsQuitRequested() && (frame_limit == 0 || rendered_frames < frame_limit)) {
        if (!engine.PollEvents()) {
            std::cerr << "Could not process window events.\n";
            engine.Shutdown();
            return 1;
        }
        if (engine.IsQuitRequested()) {
            break;
        }
        if (!engine.Tick()) {
            std::cerr << "Engine tick failed: " << engine.GetLastError() << '\n';
            engine.Shutdown();
            return 1;
        }

        const auto frame = engine.BeginFrame();
        if (frame == Stratium::Graphics::FrameResult::Skipped) {
            continue;
        }
        if (frame == Stratium::Graphics::FrameResult::Error) {
            std::cerr << "Could not begin frame: " << engine.GetLastError() << '\n';
            engine.Shutdown();
            return 1;
        }

        bool draw_succeeded = true;
        for (const auto& body : render_bodies) {
            const auto* transform = world.TryGetTransform(body.entity);
            if (!transform || !engine.GetRenderer().DrawMesh(
                    body.mesh,
                    projection * view * MakeModelMatrix(*transform, body.scale))) {
                draw_succeeded = false;
                break;
            }
        }
        if (!draw_succeeded) {
            std::cerr << "3D physics draw failed: "
                      << engine.GetRenderer().GetLastError() << '\n';
            engine.EndFrame();
            engine.Shutdown();
            return 1;
        }
        if (!engine.EndFrame()) {
            std::cerr << "Could not present frame: "
                      << engine.GetRenderer().GetLastError() << '\n';
            engine.Shutdown();
            return 1;
        }
        ++rendered_frames;
    }

    std::cout << "Presented " << rendered_frames
              << " Vulkan frames with Jolt 3D rigid bodies.\n";
    if (frame_limit > 0) {
        bool physics_advanced = false;
        bool transforms_synchronized = true;
        for (const auto& body : dynamic_bodies) {
            const auto& rigid_body = world.GetRegistry().Get<Stratium::RigidBody>(body.entity);
            const auto state = engine.GetPhysics().GetBodyState(rigid_body.GetHandle());
            const auto* transform = world.TryGetTransform(body.entity);
            if (!state || !transform) {
                transforms_synchronized = false;
                break;
            }
            physics_advanced = physics_advanced || state->position.y < body.initial_y - 0.1f;
            transforms_synchronized = transforms_synchronized &&
                glm::length(transform->GetLocalPosition() - state->position) < 0.001f;
        }
        if (!physics_advanced || !transforms_synchronized) {
            std::cerr << "3D physics did not advance or synchronize ECS Transforms.\n";
            engine.GetRenderer().DestroyMesh(sphere_mesh);
            engine.GetRenderer().DestroyMesh(cube_mesh);
            engine.Shutdown();
            return 1;
        }
        std::cout << "Jolt bodies advanced and synchronized with ECS Transforms.\n";
    }

    const bool resources_released =
        engine.GetRenderer().DestroyMesh(sphere_mesh) &&
        engine.GetRenderer().DestroyMesh(cube_mesh);
    if (!resources_released) {
        std::cerr << "Could not release demo meshes: "
                  << engine.GetRenderer().GetLastError() << '\n';
        engine.Shutdown();
        return 1;
    }
    engine.Shutdown();
    return 0;
}
